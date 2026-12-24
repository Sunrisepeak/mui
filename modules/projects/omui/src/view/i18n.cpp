module omui.view;

import std;
import mcpplibs.os;
import omui.core;
import mlibs.i18n;

namespace omui {  // names this file uses unqualified, from their owner
using mlibs::log::Log;
}

namespace omui {

namespace {

constexpr Log i18n_log{"i18n"};

}  // namespace

struct Languages::Impl {
    mutable std::mutex                         lock;
    mlibs::i18n::Library                              library;
    std::vector<mlibs::i18n::Locale>                  requested;
    mlibs::i18n::Locale                               fallback{"en", "", "", {}, ""};
    std::unique_ptr<mlibs::i18n::Translator>          translator;
    std::atomic<std::uint64_t>                 generation{0};
    std::set<std::string, std::less<>>         missing;  // keys logged as missing

    // What is spoken here: this thread's own languages, else the person's. Under the lock.
    [[nodiscard]] const mlibs::i18n::Translator& spoken() const;

    void remake() {  // under the lock
        translator = std::make_unique<mlibs::i18n::Translator>(library, requested, fallback);
        missing.clear();
        generation.fetch_add(1, std::memory_order_relaxed);
    }
};

struct Languages::Here::Spoken {
    mlibs::i18n::Translator          translator;
    std::vector<mlibs::i18n::Locale> requested;
};

namespace {

// What this thread speaks instead of the person's languages, while a Languages::Here lives.
thread_local const Languages::Here::Spoken* here = nullptr;

// This thread's signal of the language (signals belong to their thread).
Signal<std::uint64_t>& thread_signal(std::uint64_t generation) {
    thread_local std::optional<Signal<std::uint64_t>> s;
    if (!s) s = signal(generation);
    return *s;
}

}  // namespace

const mlibs::i18n::Translator& Languages::Impl::spoken() const { return here ? here->translator : *translator; }

Languages::Languages() : impl_(std::make_unique<Impl>()) {
    std::scoped_lock g(impl_->lock);
    impl_->remake();
}
Languages::~Languages() = default;

Languages::Here::Here(const Languages& of, std::vector<mlibs::i18n::Locale> requested) : before_(here) {
    std::scoped_lock g(of.impl_->lock);
    spoken_ = std::make_unique<Spoken>(mlibs::i18n::Translator(of.impl_->library, requested, of.impl_->fallback), requested);
    here = spoken_.get();
}
Languages::Here::~Here() { here = before_; }

void Languages::edit(const std::function<void(mlibs::i18n::Library&)>& change) {
    {
        std::scoped_lock g(impl_->lock);
        change(impl_->library);
        impl_->remake();
    }
    thread_signal(0).set(generation());
}

std::expected<void, std::vector<mlibs::json::Problem>> Languages::add_messages(const mlibs::i18n::Locale& locale, std::string_view json, std::string_view file) {
    auto catalog = mlibs::i18n::read_messages(json, file);
    if (!catalog) return std::unexpected(std::move(catalog.error()));
    edit([&](mlibs::i18n::Library& lib) { lib.catalog(locale).add(std::move(*catalog)); });
    return {};
}

void Languages::request(std::vector<mlibs::i18n::Locale> requested) {
    {
        std::scoped_lock g(impl_->lock);
        impl_->requested = std::move(requested);
        impl_->remake();
    }
    thread_signal(0).set(generation());
    i18n_log.info("languages: {}", tag());
}

void Languages::set_fallback(mlibs::i18n::Locale source) {
    {
        std::scoped_lock g(impl_->lock);
        impl_->fallback = std::move(source);
        impl_->remake();
    }
    thread_signal(0).set(generation());
}

std::vector<mlibs::i18n::Locale> Languages::requested() const {
    std::scoped_lock g(impl_->lock);
    return here ? here->requested : impl_->requested;
}

std::vector<mlibs::i18n::Locale> Languages::chain() const {
    std::scoped_lock g(impl_->lock);
    return impl_->spoken().chain();
}

mlibs::i18n::Translator::Result Languages::translate(std::string_view key, const mlibs::i18n::Args& args) const {
    std::scoped_lock g(impl_->lock);
    const mlibs::i18n::Translator& translator = impl_->spoken();
    auto r = translator.translate(key, args);
    if (!r.found) {
        // A key no catalog has is its own message (MessageFormat 2), so a
        // source-language key reads well before any translation exists.
        if (auto m = mlibs::i18n::Message::parse(key)) r.text = m->format(translator.formatter(), args, &r.errors);
        if (impl_->missing.emplace(key).second) i18n_log.debug("no message `{}` in {}: shown as written", key, translator.chain().back().tag());
    }
    for (const auto& e : r.errors)
        if (r.found) i18n_log.warn("`{}`: {}", key, e);
    return r;
}

std::string Languages::number(double value, const mlibs::i18n::NumberOptions& options) const {
    std::scoped_lock g(impl_->lock);
    return impl_->spoken().formatter().number(value, options).text;
}

std::string Languages::date(const mlibs::i18n::CivilTime& t, mlibs::i18n::DateStyle style) const {
    std::scoped_lock g(impl_->lock);
    return impl_->spoken().formatter().date(t, style);
}

std::string Languages::tag() const {
    std::scoped_lock g(impl_->lock);
    const std::vector<mlibs::i18n::Locale>& requested = here ? here->requested : impl_->requested;
    return requested.empty() ? impl_->fallback.tag() : requested.front().tag();
}

void Languages::track() const { (void)thread_signal(generation()).get(); }

std::uint64_t Languages::generation() const noexcept { return impl_->generation.load(std::memory_order_relaxed); }

Languages& languages() {
    static Languages l;
    return l;
}

std::string translate(std::string_view key, const Value& args) {
    Languages& l = languages();
    l.track();
    mlibs::i18n::Args a;
    if (const auto* m = args.map())
        for (const auto& [k, v] : *m) a.set(k, mlibs::i18n::arg_of(v));
    return l.translate(key, a).text;
}

Source tr(std::string key, std::vector<TrArg> args) {
    return Source{std::nullopt,
                  [key = std::move(key), args = std::move(args)] {
                      Languages& l = languages();
                      l.track();
                      mlibs::i18n::Args a;
                      for (const TrArg& x : args) {
                          if (const auto* c = std::get_if<mlibs::i18n::Arg>(&x.value)) a.set(x.name, *c);
                          else a.set(x.name, mlibs::i18n::arg_of(std::get<Source>(x.value).current()));
                      }
                      return Value(l.translate(key, a).text);
                  },
                  {}};
}

std::vector<mlibs::i18n::Locale> system_locales() {
    namespace os = mcpplibs::os;
    std::vector<mlibs::i18n::Locale> out;
    auto add = [&](std::string_view tag) {
        if (tag.empty()) return;
        if (auto l = mlibs::i18n::Locale::parse(tag); l && std::ranges::find(out, *l) == out.end()) out.push_back(std::move(*l));
    };
    // POSIX: LC_ALL wins, then LC_MESSAGES, then LANG; GNU's LANGUAGE lists more, colon-separated.
    std::string first;
    for (const char* v : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if (auto value = os::env::get(v); value && !value->empty()) {
            first = *value;
            break;
        }
    if (auto list = os::env::get("LANGUAGE"); list && !list->empty() && first != "C" && first != "POSIX") {
        for (std::size_t from = 0; from <= list->size();) {
            const std::size_t colon = std::min(list->find(':', from), list->size());
            add(std::string_view(*list).substr(from, colon - from));
            from = colon + 1;
        }
    }
    add(first);
    return out;
}

}  // namespace omui
