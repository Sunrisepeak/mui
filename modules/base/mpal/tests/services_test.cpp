// mpal's services spoken as their services hear them. Notifications: a call
// laid out by the D-Bus specification's alignment, the EXTERNAL
// authentication, Hello, then Notify with every argument where it belongs —
// against a bus of the test's own (a local socket), so it runs anywhere; and
// the person's answers coming back as the service's signals.
import std;
import mcpplibs.mpal;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace dbus = mcpplibs::mpal::dbus;

namespace {

using dbus::Value;

Value field(std::uint8_t code, std::string signature, Value value) {
    return Value{std::vector<Value>{Value{code}, Value{dbus::Variant{std::move(signature), std::make_shared<Value>(std::move(value))}}}};
}

// A message as a bus sends it: its kind and serial, header fields, a body by signature.
std::string message_bytes(dbus::Kind kind, std::uint32_t serial, std::vector<Value> fields, std::string_view signature, std::span<const Value> body_values) {
    const auto body = dbus::marshal(signature, body_values).value();
    if (!signature.empty()) fields.push_back(field(8, "g", Value::of(std::string(signature))));
    std::string header{'l', static_cast<char>(kind), '\0', '\1'};
    for (const std::uint32_t word : {static_cast<std::uint32_t>(body.size()), serial})
        for (int index = 0; index < 4; ++index) header.push_back(static_cast<char>((word >> (8 * index)) & 0xFF));
    header += dbus::marshal("a(yv)", std::array{Value{std::move(fields)}}, header.size()).value();
    while (header.size() % 8 != 0) header.push_back('\0');
    return header + body;
}

// A reply: REPLY_SERIAL (5, u).
std::string reply_bytes(std::uint32_t serial, std::uint32_t reply_to, std::string_view signature, std::span<const Value> body_values) {
    return message_bytes(dbus::Kind::reply, serial, {field(5, "u", Value{reply_to})}, signature, body_values);
}

// A signal: PATH (1, o), INTERFACE (2, s), MEMBER (3, s).
std::string signal_at(std::uint32_t serial, std::string path, std::string interface, std::string member, std::string_view signature,
                      std::span<const Value> body_values) {
    return message_bytes(dbus::Kind::signal, serial,
                         {field(1, "o", Value::of(std::move(path))), field(2, "s", Value::of(std::move(interface))), field(3, "s", Value::of(std::move(member)))},
                         signature, body_values);
}

// One of the notification service's signals.
std::string signal_bytes(std::uint32_t serial, std::string member, std::string_view signature, std::span<const Value> body_values) {
    return signal_at(serial, "/org/freedesktop/Notifications", "org.freedesktop.Notifications", std::move(member), signature, body_values);
}

// An a{sv}'s value for `key` (none: absent).
const Value* option(const Value& dictionary, std::string_view key) {
    if (const auto* entries = std::get_if<std::vector<Value>>(&dictionary.data))
        for (const Value& entry : *entries)
            if (const auto* pair = std::get_if<std::vector<Value>>(&entry.data); pair && pair->size() == 2)
                if (const auto* name = std::get_if<std::string>(&(*pair)[0].data); name && *name == key)
                    if (const auto* held = std::get_if<dbus::Variant>(&(*pair)[1].data)) return held->second.get();
    return nullptr;
}

Value variant_of(std::string signature, Value inner) { return Value{dbus::Variant{std::move(signature), std::make_shared<Value>(std::move(inner))}}; }

// A bus of the test's own: answers the authentication, then hands each message
// to `answer`, which writes what the bus says back, until it has handled `count`;
// open until the case ends it (end()).
struct FakeBus {
    std::filesystem::path                       dir = std::filesystem::temp_directory_path() / std::format("mpal-bus-{}", std::random_device{}());
    std::optional<mcpplibs::os::ipc::listener>  listener;
    std::vector<dbus::Message>                  heard;
    std::vector<std::string>                    said;
    std::binary_semaphore                       ended{0};
    std::jthread                                thread;

    template <class Answer>
    FakeBus(int count, Answer answer) {
        std::filesystem::create_directories(dir);
        if (auto listening = mcpplibs::os::ipc::listener::listen(dir, "bus")) listener.emplace(std::move(*listening));
        if (!listener) return;
        thread = std::jthread([this, count, answer] {
            auto peer = listener->accept_for(std::chrono::milliseconds(5000));
            if (!peer || !*peer) return;
            auto& connection = **peer;
            std::string pending;
            const auto line = [&]() -> std::string {
                while (!pending.contains("\r\n")) {
                    auto chunk = connection.read_for(std::chrono::milliseconds(3000));
                    if (!chunk || !*chunk || (*chunk)->empty()) return {};
                    pending += **chunk;
                }
                const auto end = pending.find("\r\n");
                std::string out = pending.substr(0, end);
                pending.erase(0, end + 2);
                return out;
            };
            said.push_back(line());
            (void)connection.write("DATA\r\n");
            said.push_back(line());
            (void)connection.write("OK 0123456789abcdef\r\n");
            said.push_back(line());
            for (int answered = 0; answered < count;) {
                auto message = dbus::read_message(pending);
                if (!message) return;
                if (!*message) {
                    auto chunk = connection.read_for(std::chrono::milliseconds(3000));
                    if (!chunk || !*chunk || (*chunk)->empty()) return;
                    pending += **chunk;
                    continue;
                }
                auto [read, used] = std::move(**message);
                pending.erase(0, used);
                heard.push_back(read);
                (void)connection.write(answer(read));
                ++answered;
            }
            (void)ended.try_acquire_for(std::chrono::seconds(5));
        });
    }
    void end() {
        if (!thread.joinable()) return;
        ended.release();
        thread.join();
    }
    ~FakeBus() {
        end();
        std::filesystem::remove_all(dir);
    }
};

std::string_view code_name(mcpplibs::mpal::Error::Code code) {
    switch (code) {
        case mcpplibs::mpal::Error::Code::unsupported: return "unsupported";
        case mcpplibs::mpal::Error::Code::unavailable: return "unavailable";
        case mcpplibs::mpal::Error::Code::refused: return "refused";
        default: return "failed";
    }
}

// What the system's centre says to a program: opened and shown, or why not.
std::string centre_says() {
    // docs: readme
    auto notes = mcpplibs::mpal::Notifier::open();
    if (!notes) return std::format("open {}: {}", code_name(notes.error().code), notes.error().text);
    auto shown = notes->show({.application = "mpal probe", .title = "mpal", .body = "a probe of the system's notifications", .actions = {{"open", "Open"}}});
    if (!shown) return std::format("show {}: {}", code_name(shown.error().code), shown.error().text);
    auto answer = notes->next(std::chrono::milliseconds(200));
    if (!answer) return std::format("next {}: {}", code_name(answer.error().code), answer.error().text);
    (void)notes->close(*shown);
    return std::format("shown {}", *shown);
    // docs: end
}

}  // namespace

// A copy of this program (inside an .app on macOS): what the centre said, on its output.
child notify_probe{"notify-probe", [](std::vector<std::string>) {
    std::println("{}", centre_says());
    return 0;
}};

UTest cases{"mpal.notify", [] {
    "a call laid out as the specification says: header, fields 8-aligned, strings with their length and nul"_test = [] {
        const std::string bytes = dbus::message_bytes({.destination = "org.freedesktop.DBus", .path = "/org/freedesktop/DBus",
                                                       .interface = "org.freedesktop.DBus", .member = "Hello"}, 1);
        expect(bytes.substr(0, 4) == std::string_view("l\1\0\1", 4)) << "little-endian, a method call, version 1";
        expect(bytes[16] == '\1' && bytes.substr(17, 3) == std::string_view("\1o\0", 3)) << "the first field: PATH, an object path";
        expect(eq(static_cast<int>(static_cast<unsigned char>(bytes[20])), 21) && bytes.substr(24, 21) == "/org/freedesktop/DBus") << "its length, then itself";
        expect(eq(bytes.size() % 8, std::size_t{0})) << "no body: the header padded to 8";
        const auto read = dbus::read_message(bytes);
        expect(read && *read && (*read)->first.member == "Hello" && (*read)->first.destination == "org.freedesktop.DBus" && (*read)->second == bytes.size());
        // Values of every kind there and back, from an odd offset (alignment counts from the message's start).
        using dbus::Value;
        const std::array values{Value{std::uint8_t{7}}, Value{true}, Value{std::int32_t{-5}}, Value{std::uint64_t{1} << 40}, Value{2.5}, Value::of("hé"),
                                Value{std::vector<Value>{Value{std::vector<Value>{Value::of("k"), Value{dbus::Variant{"i", std::make_shared<Value>(Value{std::int32_t{9}})}}}}}}};
        const auto laid = dbus::marshal("ybitdsa{sv}", values, 3);
        expect(laid.has_value());
        const auto back = dbus::unmarshal("ybitdsa{sv}", laid.value_or(""), 3);
        expect(back && back->size() == 7 && std::get<std::int32_t>((*back)[2].data) == -5 && std::get<std::string>((*back)[5].data) == "hé");
    };

    "Notify on a bus: authenticated, said hello, every argument where the service reads it; its id answered"_test = [] {
        std::uint32_t serial = 100;
        std::optional<FakeBus> bus;
        bus.emplace(2, [&serial](const dbus::Message& read) {
            if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
            return reply_bytes(++serial, read.serial, "u", std::array{Value{std::uint32_t{42}}});
        });
        auto connected = dbus::Bus::at(bus->dir, "bus");
        expect(connected.has_value()) << (connected ? std::string() : connected.error().text);
        if (connected) {
            expect(connected->name() == ":1.7") << "Hello's unique name";
            const auto id = mcpplibs::mpal::notify_on(*connected, {.application = "Notes", .title = "Saved", .body = "notes.md",
                                                         .actions = {{"open", "Open"}}, .shown = std::chrono::milliseconds(5000)});
            expect(id && *id == 42u) << (id ? std::string() : id.error().text);
        }
        bus->end();
        const auto said = bus->said;
        const auto heard = bus->heard;
        expect(eq(said.size(), std::size_t{3}) && said[0] == std::string("\0AUTH EXTERNAL", 14) && said[1] == "DATA" && said[2] == "BEGIN");
        expect(eq(heard.size(), std::size_t{2}));
        if (heard.size() == 2) {
            const dbus::Message& notify = heard[1];
            expect(notify.member == "Notify" && notify.interface == "org.freedesktop.Notifications" && notify.signature == "susssasa{sv}i");
            expect(eq(notify.body.size(), std::size_t{8}));
            if (notify.body.size() == 8) {
                expect(std::get<std::string>(notify.body[0].data) == "Notes" && std::get<std::string>(notify.body[3].data) == "Saved" &&
                       std::get<std::string>(notify.body[4].data) == "notes.md");
                expect(eq(std::get<std::vector<Value>>(notify.body[5].data).size(), std::size_t{2})) << "the action's key and label";
                expect(eq(std::get<std::int32_t>(notify.body[7].data), 5000));
            }
        }
    };

    "the person's answers: an action chosen, dismissed, closed by the application; another application's not heard"_test = [] {
        std::uint32_t serial = 100;
        std::optional<FakeBus> bus;
        bus.emplace(5, [&serial](const dbus::Message& read) {
            if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
            if (read.member == "AddMatch") return reply_bytes(++serial, read.serial, "", {});
            if (read.member == "Notify") {
                const std::uint32_t id = std::get<std::string>(read.body[3].data) == "Saved" ? 42 : 43;
                // Another application's notification closing arrives before the reply: kept, then passed over.
                std::string out = signal_bytes(++serial, "NotificationClosed", "uu", std::array{Value{std::uint32_t{7}}, Value{std::uint32_t{2}}});
                out += reply_bytes(++serial, read.serial, "u", std::array{Value{id}});
                if (id == 42) {
                    out += signal_bytes(++serial, "ActionInvoked", "us", std::array{Value{std::uint32_t{42}}, Value::of("open")});
                    out += signal_bytes(++serial, "NotificationClosed", "uu", std::array{Value{std::uint32_t{42}}, Value{std::uint32_t{2}}});
                }
                return out;
            }
            // CloseNotification: done, and the service says so.
            const auto id = std::get<std::uint32_t>(read.body[0].data);
            return reply_bytes(++serial, read.serial, "", {}) +
                   signal_bytes(++serial, "NotificationClosed", "uu", std::array{Value{id}, Value{std::uint32_t{3}}});
        });
        auto connected = dbus::Bus::at(bus->dir, "bus");
        expect(connected.has_value());
        if (!connected) return;
        auto notes = mcpplibs::mpal::Notifier::on(std::move(*connected));
        expect(notes.has_value()) << (notes ? std::string() : notes.error().text);
        if (!notes) return;
        const auto saved = notes->show({.application = "Notes", .title = "Saved", .actions = {{"open", "Open"}}});
        expect(saved && *saved == 42u);
        const auto chosen = notes->next(std::chrono::milliseconds(2000));
        expect(chosen && *chosen && (*chosen)->id == 42u && (*chosen)->kind == mcpplibs::mpal::Answer::Kind::chosen && (*chosen)->key == "open")
            << "the action chosen, by its key; another application's closing passed over";
        const auto dismissed = notes->next(std::chrono::milliseconds(2000));
        expect(dismissed && *dismissed && (*dismissed)->id == 42u && (*dismissed)->kind == mcpplibs::mpal::Answer::Kind::dismissed);
        const auto synced = notes->show({.application = "Notes", .title = "Synced"});
        expect(synced && *synced == 43u);
        expect(notes->close(43).has_value());
        const auto closed = notes->next(std::chrono::milliseconds(2000));
        expect(closed && *closed && (*closed)->id == 43u && (*closed)->kind == mcpplibs::mpal::Answer::Kind::closed) << "taken back";
        const auto quiet = notes->next(std::chrono::milliseconds(50));
        expect(quiet && !*quiet) << "nothing more";
        bus->end();
        expect(bus->heard.size() == 5 && bus->heard[1].member == "AddMatch" &&
               std::get<std::string>(bus->heard[1].body[0].data).contains("interface='org.freedesktop.Notifications'"));
    };

    "a listener waits as long as there may be answers; stopped from another thread, its wait ends at once"_test = [] {
        std::uint32_t serial = 100;
        std::optional<FakeBus> bus;
        bus.emplace(2, [&serial](const dbus::Message& read) {
            if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
            return reply_bytes(++serial, read.serial, "", {});  // AddMatch
        });
        auto connected = dbus::Bus::at(bus->dir, "bus");
        expect(connected.has_value());
        if (!connected) return;
        auto listener = mcpplibs::mpal::Notifier::listen(std::move(*connected));
        expect(listener.has_value()) << (listener ? std::string() : listener.error().text);
        if (!listener) return;
        const auto began = std::chrono::steady_clock::now();
        std::expected<std::optional<mcpplibs::mpal::Answer>, mcpplibs::mpal::Error> heard = std::optional<mcpplibs::mpal::Answer>{};
        std::jthread waiting([&] { heard = listener->next(std::chrono::hours(1)); });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        listener->stop();
        waiting.join();
        const auto waited = std::chrono::steady_clock::now() - began;
        expect(heard.has_value() && !*heard) << "none came: " << (heard ? std::string() : heard.error().text);
        expect(waited < std::chrono::seconds(5)) << std::format("woken, not timed out ({} ms)", std::chrono::duration_cast<std::chrono::milliseconds>(waited).count());
        const auto later = listener->next(std::chrono::hours(1));
        expect(later.has_value() && !*later) << "and every later wait answers at once";
        bus->end();
    };

    "against a real bus (dbus-daemon): the match rule asked of it, the service's signals it routes heard"_test = [] {
        namespace os = mcpplibs::os;
        const auto daemon = os::env::find_executable("dbus-daemon");
        const auto sender = os::env::find_executable("dbus-send");
        if (!daemon || !sender) skip("no dbus-daemon here");
        const auto dir = std::filesystem::temp_directory_path() / std::format("mpal-real-bus-{}", std::random_device{}());
        std::filesystem::create_directories(dir);
        const std::string socket = os::fs::utf8(dir / "bus");
        // A session bus of the test's own: anyone on it may send and listen.
        (void)os::fs::write_atomic(dir / "session.conf", std::format(R"(<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:path={}</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>)", socket));
        os::process::spawn_options options;
        options.program = *daemon;
        options.args = {std::format("--config-file={}", os::fs::utf8(dir / "session.conf")), "--nofork", "--print-address"};
        options.out = os::process::stdio::pipe;
        options.err = os::process::stdio::null;
        options.bound_lifetime = true;
        auto bus_process = os::process::process::spawn(options);
        expect(fatal(bus_process.has_value()));
        (void)bus_process->read_output_for(std::chrono::milliseconds(5000));  // its address: it listens
        std::optional<dbus::Bus> connected;
        for (int tries = 0; tries < 50 && !connected; ++tries) {
            if (auto bus = dbus::Bus::at(dir, "bus")) connected.emplace(std::move(*bus));
            else std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        expect(fatal(connected.has_value())) << "connected to dbus-daemon";
        expect(connected->name().starts_with(":")) << "the unique name the daemon gave";
        auto notes = mcpplibs::mpal::Notifier::listen(std::move(*connected));
        expect(fatal(notes.has_value())) << (notes ? std::string() : notes.error().text);
        const auto send = [&](std::vector<std::string> arguments) {
            os::process::spawn_options said;
            said.program = *sender;
            said.args = {std::format("--bus=unix:path={}", socket), "--type=signal", "/org/freedesktop/Notifications"};
            said.args.insert(said.args.end(), arguments.begin(), arguments.end());
            said.out = said.err = os::process::stdio::null;
            const auto ran = os::process::run(said);
            expect(ran.has_value()) << "dbus-send";
        };
        send({"org.freedesktop.Notifications.ActionInvoked", "uint32:42", "string:open"});
        const auto chosen = notes->next(std::chrono::milliseconds(3000));
        expect(chosen && *chosen && (*chosen)->id == 42u && (*chosen)->kind == mcpplibs::mpal::Answer::Kind::chosen && (*chosen)->key == "open");
        send({"org.freedesktop.Notifications.NotificationClosed", "uint32:42", "uint32:1"});
        const auto expired = notes->next(std::chrono::milliseconds(3000));
        expect(expired && *expired && (*expired)->kind == mcpplibs::mpal::Answer::Kind::expired);
        send({"org.example.Other.Said", "uint32:42", "uint32:1"});
        const auto other = notes->next(std::chrono::milliseconds(300));
        expect(other && !*other) << "another interface's signal: not asked for, not routed";
        (void)bus_process->kill();
        (void)bus_process->wait();  // ended, its socket removed by itself: then the directory
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    };

    "macOS: a bare program told it needs a bundle; inside an .app, the notification centre answers — shown, or refused with its reason"_test = [] {
        namespace os = mcpplibs::os;
        if constexpr (os::is_macos) {
            const auto bare = mcpplibs::mpal::Notifier::open();
            expect(!bare && bare.error().code == mcpplibs::mpal::Error::Code::unavailable && bare.error().text.contains("bundle identifier"))
                << (bare ? std::string("opened") : bare.error().text);
            const auto app = std::filesystem::temp_directory_path() / std::format("MpalProbe-{}.app", std::random_device{}());
            std::filesystem::create_directories(app / "Contents" / "MacOS");
            (void)os::fs::write_atomic(app / "Contents" / "Info.plist", R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleIdentifier</key><string>org.openmui.mpal.probe</string>
<key>CFBundleExecutable</key><string>mpal-probe</string>
<key>CFBundleName</key><string>MpalProbe</string>
<key>CFBundlePackageType</key><string>APPL</string>
</dict></plist>
)");
            const auto command = child_command("notify-probe");
            const auto inside = app / "Contents" / "MacOS" / "mpal-probe";
            std::filesystem::copy_file(os::fs::from_utf8(command.front()), inside);
            os::process::spawn_options options;
            options.program = inside;
            options.args.assign(command.begin() + 1, command.end());
            options.out = os::process::stdio::pipe;
            options.err = os::process::stdio::pipe;
            const auto ran = os::process::run(options);
            expect(fatal(ran.has_value()));
            const std::string said = ran->out;
            expect(said.starts_with("shown ") || said.starts_with("show refused: ")) << "out: " << said << " err: " << ran->err;
            std::filesystem::remove_all(app);
        }
    };

    "Windows: the application named by its Start menu shortcut; a toast shown, or refused with its reason; no answer without a person"_test = [] {
        namespace os = mcpplibs::os;
        if constexpr (os::is_windows) {
            const std::string said = centre_says();
            expect(said.starts_with("shown ") || said.starts_with("show refused: ")) << said;
            const auto roaming = os::env::get("APPDATA");
            expect(roaming && std::filesystem::exists(os::fs::from_utf8(*roaming) / "Microsoft" / "Windows" / "Start Menu" / "Programs" / "mpal probe.lnk"))
                << "the shortcut that names it";
        }
    };

    "where there is no session bus: unavailable, said"_test = [] {
        auto none = dbus::Bus::at(std::filesystem::temp_directory_path() / "mpal-no-bus-here", "bus");
        expect(!none && none.error().code == mcpplibs::mpal::Error::Code::unavailable);
    };
}};

// Choosing files through the desktop portal, against a portal of the test's own.
UTest picking{"mpal.pick", [] {
    // A portal that answers OpenFile or SaveFile with the request's handle, then the person's answer on it.
    struct Portal {
        std::uint32_t                   serial = 100;
        std::uint32_t                   response = 0;
        std::vector<std::string>        uris;
        std::string                     request;
        std::optional<FakeBus>          bus;
        Portal(std::uint32_t answer, std::vector<std::string> given) : response(answer), uris(std::move(given)) {
            bus.emplace(3, [this](const dbus::Message& read) {
                if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
                if (read.member == "AddMatch") return reply_bytes(++serial, read.serial, "", {});
                const Value* token = read.body.size() == 3 ? option(read.body[2], "handle_token") : nullptr;
                request = std::format("/org/freedesktop/portal/desktop/request/1_7/{}", token ? std::get<std::string>(token->data) : std::string());
                std::vector<Value> listed;
                for (const std::string& uri : uris) listed.push_back(Value::of(uri));
                const std::array results{Value{response},
                                         Value{std::vector<Value>{Value{std::vector<Value>{Value::of("uris"), variant_of("as", Value{std::move(listed)})}}}}};
                return reply_bytes(++serial, read.serial, "o", std::array{Value::of(request)}) +
                       signal_at(++serial, request, "org.freedesktop.portal.Request", "Response", "ua{sv}", results);
            });
        }
    };

    "files chosen: the answer listened for before the request is made, every option where the portal reads it"_test = [] {
        Portal portal(0, {"file:///home/ada/My%20Pictures/cat.png", "file:///home/ada/b%C3%A9.jpg"});
        auto connected = dbus::Bus::at(portal.bus->dir, "bus");
        expect(fatal(connected.has_value()));
        const auto chosen = mcpplibs::mpal::pick_on(*connected,
                                          {.kind = mcpplibs::mpal::Pick::Kind::open, .title = "Open a picture", .filters = {{"Pictures", {"png", "jpg"}}}, .many = true,
                                           .start = "/home/ada"},
                                          std::chrono::milliseconds(3000));
        expect(chosen && chosen->size() == 2) << (chosen ? std::to_string(chosen->size()) : chosen.error().text);
        if (chosen && chosen->size() == 2) {
            expect(mcpplibs::os::fs::utf8((*chosen)[0]) == "/home/ada/My Pictures/cat.png") << "percent-decoded";
            expect(mcpplibs::os::fs::utf8((*chosen)[1]) == "/home/ada/bé.jpg") << "UTF-8 percent-decoded";
        }
        portal.bus->end();
        const auto& heard = portal.bus->heard;
        expect(fatal(heard.size() == 3));
        expect(heard[1].member == "AddMatch" && std::get<std::string>(heard[1].body[0].data).contains(portal.request)) << "listened for first, on the request's path";
        const dbus::Message& asked = heard[2];
        expect(asked.member == "OpenFile" && asked.interface == "org.freedesktop.portal.FileChooser" && asked.signature == "ssa{sv}");
        expect(std::get<std::string>(asked.body[1].data) == "Open a picture");
        const Value* many = option(asked.body[2], "multiple");
        expect(many && std::get<bool>(many->data)) << "several files";
        const Value* filters = option(asked.body[2], "filters");
        expect(filters && std::get<std::vector<Value>>(filters->data).size() == 1) << "one filter";
        const Value* folder = option(asked.body[2], "current_folder");
        expect(folder && std::get<std::vector<Value>>(folder->data).size() == std::string_view("/home/ada").size() + 1) << "the folder's bytes, nul-terminated";
    };

    "cancelled: nothing chosen; saving: SaveFile, with the name offered"_test = [] {
        Portal cancelled(1, {});
        auto connected = dbus::Bus::at(cancelled.bus->dir, "bus");
        expect(fatal(connected.has_value()));
        const auto nothing = mcpplibs::mpal::pick_on(*connected, {.kind = mcpplibs::mpal::Pick::Kind::open}, std::chrono::milliseconds(3000));
        expect(nothing && nothing->empty()) << "cancelled: none";
        cancelled.bus->end();

        Portal saving(0, {"file:///home/ada/notes.md"});
        auto again = dbus::Bus::at(saving.bus->dir, "bus");
        expect(fatal(again.has_value()));
        const auto saved = mcpplibs::mpal::pick_on(*again, {.kind = mcpplibs::mpal::Pick::Kind::save, .title = "Save notes", .name = "notes.md"}, std::chrono::milliseconds(3000));
        expect(saved && saved->size() == 1);
        saving.bus->end();
        expect(fatal(saving.bus->heard.size() == 3));
        expect(saving.bus->heard[2].member == "SaveFile");
        const Value* name = option(saving.bus->heard[2].body[2], "current_name");
        expect(name && std::get<std::string>(name->data) == "notes.md");
    };

    "whether a portal is here: the bus asked whether its name has an owner"_test = [] {
        for (const bool here : {true, false}) {
            std::uint32_t serial = 100;
            std::optional<FakeBus> bus;
            bus.emplace(2, [&serial, here](const dbus::Message& read) {
                if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
                return reply_bytes(++serial, read.serial, "b", std::array{Value{here}});
            });
            auto connected = dbus::Bus::at(bus->dir, "bus");
            expect(fatal(connected.has_value()));
            expect(eq(mcpplibs::mpal::can_pick_on(*connected), here));
            bus->end();
            expect(bus->heard.size() == 2 && bus->heard[1].member == "NameHasOwner" &&
                   std::get<std::string>(bus->heard[1].body[0].data) == "org.freedesktop.portal.Desktop");
        }
    };

    "a file URI's path: decoded, a host part passed over, another scheme none"_test = [] {
        expect(mcpplibs::mpal::path_of_uri("file:///tmp/a%20b").value_or("") == std::filesystem::path("/tmp/a b"));
        expect(mcpplibs::mpal::path_of_uri("file://localhost/tmp/x").value_or("") == std::filesystem::path("/tmp/x"));
        expect(!mcpplibs::mpal::path_of_uri("https://example.org/x").has_value());
    };
}};

// The person's preferences through the desktop portal's settings, against a portal of the test's own.
UTest preferring{"mpal.preferences", [] {
    // A setting as ReadAll lists it: {key, <value>}.
    const auto setting = [](std::string key, std::string signature, Value value) {
        return Value{std::vector<Value>{Value::of(std::move(key)), variant_of(std::move(signature), std::move(value))}};
    };
    const auto changed = [](std::uint32_t serial, std::string space, std::string key, std::string signature, Value value) {
        return signal_at(serial, "/org/freedesktop/portal/desktop", "org.freedesktop.portal.Settings", "SettingChanged", "ssv",
                         std::array{Value::of(std::move(space)), Value::of(std::move(key)), variant_of(std::move(signature), std::move(value))});
    };

    "read: the standard colour scheme, GNOME's animations where the standard says nothing of motion; then each change heard"_test = [&] {
        std::uint32_t serial = 100;
        std::optional<FakeBus> bus;
        bus.emplace(4, [&](const dbus::Message& read) {
            if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
            if (read.member == "AddMatch") return reply_bytes(++serial, read.serial, "", {});
            // ReadAll: a dark scheme asked for, animations off (GNOME's "Reduce animation"), a key not read here.
            const std::vector<Value> spaces{
                Value{std::vector<Value>{Value::of("org.freedesktop.appearance"), Value{std::vector<Value>{setting("color-scheme", "u", Value{std::uint32_t{1}})}}}},
                Value{std::vector<Value>{Value::of("org.gnome.desktop.interface"),
                                         Value{std::vector<Value>{setting("clock-format", "s", Value::of("24h")), setting("enable-animations", "b", Value{false})}}}}};
            std::string out = reply_bytes(++serial, read.serial, "a{sa{sv}}", std::array{Value{spaces}});
            out += changed(++serial, "org.gnome.desktop.interface", "clock-format", "s", Value::of("12h"));  // not read here: no change
            out += changed(++serial, "org.freedesktop.appearance", "color-scheme", "u", Value{std::uint32_t{2}});  // light
            out += changed(++serial, "org.freedesktop.appearance", "color-scheme", "u", Value{std::uint32_t{2}});  // the same again: none
            out += changed(++serial, "org.freedesktop.appearance", "reduced-motion", "u", Value{std::uint32_t{0}});  // the standard's, now said
            out += changed(++serial, "org.gnome.desktop.interface", "enable-animations", "b", Value{true});  // the standard's wins: none
            out += changed(++serial, "org.freedesktop.appearance", "color-scheme", "u", Value{std::uint32_t{0}});  // no preference
            return out;
        });
        auto connected = dbus::Bus::at(bus->dir, "bus");
        expect(fatal(connected.has_value()));
        auto watch = mcpplibs::mpal::PreferenceWatch::on(std::move(*connected));
        expect(fatal(watch.has_value())) << (watch ? std::string() : watch.error().text);
        expect(watch->now().dark == std::optional(true) && watch->now().reduce_motion == std::optional(true)) << "dark; less motion (animations off)";
        const auto light = watch->next(std::chrono::milliseconds(2000));
        expect(light && *light && (*light)->dark == std::optional(false) && (*light)->reduce_motion == std::optional(true))
            << "a key not read passed over; then light";
        const auto standard = watch->next(std::chrono::milliseconds(2000));
        expect(standard && *standard && (*standard)->reduce_motion == std::optional(false)) << "the same scheme again is no change; the standard's motion said";
        const auto none = watch->next(std::chrono::milliseconds(2000));
        expect(none && *none && !(*none)->dark && (*none)->reduce_motion == std::optional(false))
            << "GNOME's animations under the standard's key change nothing; no preference: none";
        const auto quiet = watch->next(std::chrono::milliseconds(50));
        expect(quiet && !*quiet) << "nothing more";
        bus->end();
        expect(fatal(bus->heard.size() == 4));
        for (const std::size_t at : {std::size_t{1}, std::size_t{2}})
            expect(bus->heard[at].member == "AddMatch" && std::get<std::string>(bus->heard[at].body[0].data).contains("member='SettingChanged'") &&
                   std::get<std::string>(bus->heard[at].body[0].data).contains("arg0='org."))
                << "changes asked for by namespace, before the read";
        expect(bus->heard[3].member == "ReadAll" && bus->heard[3].interface == "org.freedesktop.portal.Settings" &&
               bus->heard[3].destination == "org.freedesktop.portal.Desktop");
    };

    "no portal on the bus: unavailable, said"_test = [&] {
        std::uint32_t serial = 100;
        std::optional<FakeBus> bus;
        bus.emplace(2, [&](const dbus::Message& read) {
            if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
            return message_bytes(dbus::Kind::error, ++serial,
                                 {field(4, "s", Value::of("org.freedesktop.DBus.Error.ServiceUnknown")), field(5, "u", Value{read.serial})}, "s",
                                 std::array{Value::of("The name is not activatable")});
        });
        auto connected = dbus::Bus::at(bus->dir, "bus");
        expect(fatal(connected.has_value()));
        const auto read = mcpplibs::mpal::preferences_on(*connected);
        expect(!read && read.error().code == mcpplibs::mpal::Error::Code::unavailable) << (read ? std::string("read") : read.error().text);
        bus->end();
    };

    "a watch waits as long as there may be changes; stopped from another thread, its wait ends at once"_test = [&] {
        std::uint32_t serial = 100;
        std::optional<FakeBus> bus;
        bus.emplace(4, [&](const dbus::Message& read) {
            if (read.member == "Hello") return reply_bytes(++serial, read.serial, "s", std::array{Value::of(":1.7")});
            if (read.member == "AddMatch") return reply_bytes(++serial, read.serial, "", {});
            return reply_bytes(++serial, read.serial, "a{sa{sv}}", std::array{Value{std::vector<Value>{}}});  // nothing said
        });
        auto connected = dbus::Bus::at(bus->dir, "bus");
        expect(fatal(connected.has_value()));
        auto watch = mcpplibs::mpal::PreferenceWatch::on(std::move(*connected));
        expect(fatal(watch.has_value())) << (watch ? std::string() : watch.error().text);
        expect(!watch->now().dark && !watch->now().reduce_motion) << "the system says nothing: none";
        const auto began = std::chrono::steady_clock::now();
        std::expected<std::optional<mcpplibs::mpal::Preferences>, mcpplibs::mpal::Error> heard = std::optional<mcpplibs::mpal::Preferences>{};
        std::jthread waiting([&] { heard = watch->next(std::chrono::hours(1)); });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        watch->stop();
        waiting.join();
        const auto waited = std::chrono::steady_clock::now() - began;
        expect(heard.has_value() && !*heard) << (heard ? std::string() : heard.error().text);
        expect(waited < std::chrono::seconds(5)) << std::format("woken, not timed out ({} ms)", std::chrono::duration_cast<std::chrono::milliseconds>(waited).count());
        const auto later = watch->next(std::chrono::hours(1));
        expect(later.has_value() && !*later) << "and every later wait answers at once";
        bus->end();
    };

    "against a real bus (dbus-daemon) with no portal on it: unavailable, as the daemon says the name is unknown"_test = [&] {
        namespace os = mcpplibs::os;
        const auto daemon = os::env::find_executable("dbus-daemon");
        const auto sender = os::env::find_executable("dbus-send");
        if (!daemon || !sender) skip("no dbus-daemon here");
        const auto dir = std::filesystem::temp_directory_path() / std::format("mpal-prefs-bus-{}", std::random_device{}());
        std::filesystem::create_directories(dir);
        const std::string socket = os::fs::utf8(dir / "bus");
        (void)os::fs::write_atomic(dir / "session.conf", std::format(R"(<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>session</type><listen>unix:path={}</listen><auth>EXTERNAL</auth>
<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy></busconfig>)", socket));
        os::process::spawn_options options;
        options.program = *daemon;
        options.args = {std::format("--config-file={}", os::fs::utf8(dir / "session.conf")), "--nofork", "--print-address"};
        options.out = os::process::stdio::pipe;
        options.err = os::process::stdio::null;
        options.bound_lifetime = true;
        auto bus_process = os::process::process::spawn(options);
        expect(fatal(bus_process.has_value()));
        (void)bus_process->read_output_for(std::chrono::milliseconds(5000));
        std::optional<dbus::Bus> connected;
        for (int tries = 0; tries < 50 && !connected; ++tries) {
            if (auto bus = dbus::Bus::at(dir, "bus")) connected.emplace(std::move(*bus));
            else std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        expect(fatal(connected.has_value()));
        const auto unread = mcpplibs::mpal::PreferenceWatch::on(std::move(*connected));
        expect(!unread && unread.error().code == mcpplibs::mpal::Error::Code::unavailable) << (unread ? std::string("read") : unread.error().text);
        (void)bus_process->kill();
        (void)bus_process->wait();
        std::error_code ignored;
        std::filesystem::remove_all(dir, ignored);
    };
}};
