// TLS by mbedTLS (mwrap's collection). A stream holds its TLS context and the ciphertext on either
// side of it: the context reads records from what arrived and writes records into what is to go
// out, so no call into mbedTLS blocks; the connection is read and written outside the context's
// lock, records in the order they were made. A Socket's reader and its writer can then share one
// stream: a slow peer holds back the writer alone.
module mlibs.http.tls;

import std;
import mcpplibs.os;
import mcpplibs.mwrap.mbedtls;
import mlibs.http;

namespace mlibs::http::tls {

namespace {

namespace ssl_macros = mcpplibs::mwrap::mbedtls::ssl::macros;
namespace x509_macros = mcpplibs::mwrap::mbedtls::x509_crt::macros;

std::string said(int code) {
    std::array<char, 200> text{};
    mbedtls_strerror(code, text.data(), text.size());
    return std::format("{} (-0x{:04x})", text.data(), -code);
}

void initialise() {
    static std::once_flag once;
    std::call_once(once, [] { static_cast<void>(psa_crypto_init()); });
}

const unsigned char* bytes_of(std::string_view text) {
    return reinterpret_cast<const unsigned char*>(text.data());
}

// A random generator several threads draw from, one at a time.
struct Random {
    std::mutex lock;
    mbedtls_entropy_context entropy{};
    mbedtls_ctr_drbg_context generator{};
    int seeded = -1;

    Random() {
        mbedtls_entropy_init(&entropy);
        mbedtls_ctr_drbg_init(&generator);
        constexpr std::string_view personal = "mlibs.http.tls";
        seeded = mbedtls_ctr_drbg_seed(&generator, mbedtls_entropy_func, &entropy,
                                       bytes_of(personal), personal.size());
    }
    Random(const Random&) = delete;
    Random& operator=(const Random&) = delete;
    ~Random() {
        mbedtls_ctr_drbg_free(&generator);
        mbedtls_entropy_free(&entropy);
    }

    static int draw(void* self, unsigned char* out, std::size_t length) {
        auto& random = *static_cast<Random*>(self);
        const std::scoped_lock hold(random.lock);
        return mbedtls_ctr_drbg_random(&random.generator, out, length);
    }
};

// What every stream of one side shares: its configuration, certificates and key (read-only once
// set up, so the streams of many threads use them at once).
struct Side {
    Random random;
    mbedtls_ssl_config config{};
    mbedtls_x509_crt chain{};
    mbedtls_pk_context key{};
    std::string host;  // a client's: the name checked and sent (SNI)
    std::chrono::milliseconds patience{};

    Side() {
        mbedtls_ssl_config_init(&config);
        mbedtls_x509_crt_init(&chain);
        mbedtls_pk_init(&key);
    }
    Side(const Side&) = delete;
    Side& operator=(const Side&) = delete;
    ~Side() {
        mbedtls_pk_free(&key);
        mbedtls_x509_crt_free(&chain);
        mbedtls_ssl_config_free(&config);
    }
};

const char* alpn[] = {"http/1.1",
                      nullptr};  // the protocol said in ALPN (mbedTLS keeps the pointer)

class Secured final : public Stream {
public:
    Secured(mcpplibs::os::ipc::connection connection, std::shared_ptr<Side> side)
        : connection_(std::move(connection)), side_(std::move(side)) {
        mbedtls_ssl_init(&context_);
    }
    Secured(const Secured&) = delete;
    Secured& operator=(const Secured&) = delete;
    ~Secured() override {
        mbedtls_ssl_free(&context_);
    }

    std::expected<void, std::string> handshake() {
        if (const int set = mbedtls_ssl_setup(&context_, &side_->config); set != 0)
            return std::unexpected(std::format("TLS: {}", said(set)));
        if (!side_->host.empty())
            if (const int named = mbedtls_ssl_set_hostname(&context_, side_->host.c_str());
                named != 0)
                return std::unexpected(std::format("TLS: {}", said(named)));
        mbedtls_ssl_set_bio(&context_, this, &Secured::send, &Secured::receive, nullptr);
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + side_->patience;
        for (;;) {
            int result = 0;
            {
                const std::scoped_lock hold(lock_);
                result = mbedtls_ssl_handshake(&context_);
            }
            if (auto flushed = flush(); !flushed)
                return flushed;
            if (result == 0)
                return {};
            if (result != ssl_macros::MBEDTLS_ERR_SSL_WANT_READ) {
                const auto verified = mbedtls_ssl_get_verify_result(&context_);
                if (verified != 0 && verified != static_cast<std::uint32_t>(-1)) {
                    std::array<char, 400> why{};
                    mbedtls_x509_crt_verify_info(why.data(), why.size(), "", verified);
                    return std::unexpected(std::format("TLS: the certificate: {}", why.data()));
                }
                return std::unexpected(std::format("TLS: the handshake: {}", said(result)));
            }
            const auto left =
                std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
            if (left.count() <= 0)
                return std::unexpected(
                    std::format("TLS: no handshake in {} ms", side_->patience.count()));
            auto chunk = connection_.read_for(left);
            if (!chunk)
                return std::unexpected(std::format("the connection: {}", chunk.error().message()));
            if (!*chunk)
                continue;
            if ((*chunk)->empty())
                return std::unexpected("TLS: the connection ended in the handshake");
            const std::scoped_lock hold(lock_);
            arrived_ += **chunk;
        }
    }

    std::expected<std::optional<std::string>, std::string>
    read_for(std::chrono::milliseconds timeout) override {
        using Clock = std::chrono::steady_clock;
        const auto deadline = Clock::now() + timeout;
        std::string plain(16 * 1024, '\0');
        for (;;) {
            int result = 0;
            {
                const std::scoped_lock hold(lock_);
                result = mbedtls_ssl_read(&context_, reinterpret_cast<unsigned char*>(plain.data()),
                                          plain.size());
            }
            if (auto flushed = flush(); !flushed)
                return std::unexpected(flushed.error());
            if (result > 0) {
                plain.resize(static_cast<std::size_t>(result));
                return std::optional<std::string>{std::move(plain)};
            }
            if (result == 0 || result == ssl_macros::MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
                return std::optional<std::string>{std::string()};  // the end
            if (result == ssl_macros::MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
                continue;
            if (result != ssl_macros::MBEDTLS_ERR_SSL_WANT_READ)
                return std::unexpected(std::format("TLS: {}", said(result)));
            // Past the patience, and with none: what has arrived already is still read.
            const auto left = std::max(
                std::chrono::milliseconds(0),
                std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()));
            auto chunk = connection_.read_for(left);
            if (!chunk)
                return std::unexpected(std::format("the connection: {}", chunk.error().message()));
            if (!*chunk)
                return std::optional<std::string>{};
            if ((*chunk)->empty())
                return std::optional<std::string>{std::string()};  // ended without close_notify
            const std::scoped_lock hold(lock_);
            arrived_ += **chunk;
        }
    }

    std::expected<void, std::string> write(std::string_view bytes) override {
        while (!bytes.empty()) {
            int result = 0;
            {
                const std::scoped_lock hold(lock_);
                result = mbedtls_ssl_write(&context_, bytes_of(bytes), bytes.size());
            }
            if (result < 0)
                return std::unexpected(std::format("TLS: {}", said(result)));
            bytes.remove_prefix(static_cast<std::size_t>(result));
            if (auto flushed = flush(); !flushed)
                return flushed;
        }
        return {};
    }

    void shutdown_write() override {
        {
            const std::scoped_lock hold(lock_);
            static_cast<void>(mbedtls_ssl_close_notify(&context_));
        }
        static_cast<void>(flush());
        connection_.shutdown_write();
    }

    void shutdown() override {
        connection_.shutdown();
    }
private:
    // The records made so far, written in the order they were made.
    std::expected<void, std::string> flush() {
        const std::scoped_lock order(writing_);
        std::string records;
        {
            const std::scoped_lock hold(lock_);
            records = std::exchange(leaving_, {});
        }
        if (records.empty())
            return {};
        if (auto written = connection_.write(records); !written)
            return std::unexpected(std::format("the connection: {}", written.error().message()));
        return {};
    }

    // mbedTLS's input and output: what arrived and what is to go out (under `lock_`, held by
    // whoever called into mbedTLS).
    static int send(void* self, const unsigned char* data, std::size_t length) {
        static_cast<Secured*>(self)->leaving_.append(reinterpret_cast<const char*>(data), length);
        return static_cast<int>(length);
    }
    static int receive(void* self, unsigned char* data, std::size_t length) {
        auto& arrived = static_cast<Secured*>(self)->arrived_;
        if (arrived.empty())
            return ssl_macros::MBEDTLS_ERR_SSL_WANT_READ;
        const std::size_t count = std::min(length, arrived.size());
        std::memcpy(data, arrived.data(), count);
        arrived.erase(0, count);
        return static_cast<int>(count);
    }

    mcpplibs::os::ipc::connection connection_;
    std::shared_ptr<Side> side_;
    mbedtls_ssl_context context_{};
    std::mutex lock_;     // the context, and the ciphertext either side of it
    std::mutex writing_;  // one writer at a time, records in order
    std::string arrived_, leaving_;
};

std::string timestamp(std::chrono::system_clock::time_point at) {
    return std::format("{:%Y%m%d%H%M%S}", std::chrono::floor<std::chrono::seconds>(at));
}

}  // namespace

std::expected<Identity, std::string> self_signed(std::span<const std::string> names, int days) {
    if (names.empty())
        return std::unexpected("a certificate names at least one host");
    initialise();
    Random random;
    if (random.seeded != 0)
        return std::unexpected(std::format("TLS: the random generator: {}", said(random.seeded)));
    mbedtls_pk_context key;
    mbedtls_pk_init(&key);
    mbedtls_x509write_cert writer;
    mbedtls_x509write_crt_init(&writer);
    const auto release = [&] {
        mbedtls_x509write_crt_free(&writer);
        mbedtls_pk_free(&key);
    };
    int result = mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    if (result == 0)
        result = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1,
                                     mcpplibs::mwrap::mbedtls::mbedtls_pk_ec(key), Random::draw,
                                     &random);
    if (result != 0) {
        release();
        return std::unexpected(std::format("TLS: the key: {}", said(result)));
    }
    // The names: an IP address as its bytes, anything else as a host name.
    std::vector<std::vector<unsigned char>> values;
    std::list<mbedtls_x509_san_list> alternatives;
    for (const std::string& name : names) {
        mbedtls_x509_san_list node{};
        if (const auto address = mcpplibs::os::net::address::parse(name)) {
            const auto bytes = address->bytes();
            values.emplace_back(bytes.begin(), bytes.end());
            node.node.type = x509_macros::MBEDTLS_X509_SAN_IP_ADDRESS;
        } else {
            values.emplace_back(name.begin(), name.end());
            node.node.type = x509_macros::MBEDTLS_X509_SAN_DNS_NAME;
        }
        node.node.san.unstructured_name.p = values.back().data();
        node.node.san.unstructured_name.len = values.back().size();
        alternatives.push_back(node);
    }
    for (auto at = alternatives.begin(); at != alternatives.end(); ++at)
        at->next = std::next(at) == alternatives.end() ? nullptr : &*std::next(at);
    const std::string subject = std::format("CN={}", names.front());
    std::array<unsigned char, 16> serial{};
    Random::draw(&random, serial.data(), serial.size());
    serial[0] &= 0x7f;  // a positive integer
    const auto now = std::chrono::system_clock::now();
    const std::string from = timestamp(now - std::chrono::days(1)),
                      until = timestamp(now + std::chrono::days(days));
    mbedtls_x509write_crt_set_version(&writer, x509_macros::MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&writer, MBEDTLS_MD_SHA256);
    mbedtls_x509write_crt_set_subject_key(&writer, &key);
    mbedtls_x509write_crt_set_issuer_key(&writer, &key);
    for (const auto set :
         {mbedtls_x509write_crt_set_subject_name(&writer, subject.c_str()),
          mbedtls_x509write_crt_set_issuer_name(&writer, subject.c_str()),
          mbedtls_x509write_crt_set_serial_raw(&writer, serial.data(), serial.size()),
          mbedtls_x509write_crt_set_validity(&writer, from.c_str(), until.c_str()),
          mbedtls_x509write_crt_set_basic_constraints(&writer, 0, -1),
          mbedtls_x509write_crt_set_subject_alternative_name(&writer, &alternatives.front())})
        if (set != 0) {
            release();
            return std::unexpected(std::format("TLS: the certificate: {}", said(set)));
        }
    std::array<unsigned char, 4096> pem{};
    Identity out;
    result = mbedtls_x509write_crt_pem(&writer, pem.data(), pem.size(), Random::draw, &random);
    if (result == 0) {
        out.certificate = reinterpret_cast<const char*>(pem.data());
        pem.fill(0);
        result = mbedtls_pk_write_key_pem(&key, pem.data(), pem.size());
        out.key = reinterpret_cast<const char*>(pem.data());
    }
    pem.fill(0);
    release();
    if (result != 0)
        return std::unexpected(std::format("TLS: writing the certificate: {}", said(result)));
    return out;
}

std::expected<Identity, std::string> self_signed(std::initializer_list<std::string> names,
                                                 int days) {
    return self_signed(std::span<const std::string>(names.begin(), names.size()), days);
}

std::expected<Secure, std::string> server(const Identity& identity,
                                          std::chrono::milliseconds patience) {
    initialise();
    auto side = std::make_shared<Side>();
    side->patience = patience;
    if (side->random.seeded != 0)
        return std::unexpected(
            std::format("TLS: the random generator: {}", said(side->random.seeded)));
    // PEM is read with its terminating NUL.
    if (const int parsed = mbedtls_x509_crt_parse(&side->chain, bytes_of(identity.certificate),
                                                  identity.certificate.size() + 1);
        parsed != 0)
        return std::unexpected(std::format("TLS: the certificate: {}", said(parsed)));
    if (const int parsed =
            mbedtls_pk_parse_key(&side->key, bytes_of(identity.key), identity.key.size() + 1,
                                 nullptr, 0, Random::draw, &side->random);
        parsed != 0)
        return std::unexpected(std::format("TLS: the key: {}", said(parsed)));
    if (const int set =
            mbedtls_ssl_config_defaults(&side->config, ssl_macros::MBEDTLS_SSL_IS_SERVER,
                                        ssl_macros::MBEDTLS_SSL_TRANSPORT_STREAM,
                                        ssl_macros::MBEDTLS_SSL_PRESET_DEFAULT);
        set != 0)
        return std::unexpected(std::format("TLS: {}", said(set)));
    mbedtls_ssl_conf_rng(&side->config, Random::draw, &side->random);
    mbedtls_ssl_conf_alpn_protocols(&side->config, alpn);
    if (const int set = mbedtls_ssl_conf_own_cert(&side->config, &side->chain, &side->key);
        set != 0)
        return std::unexpected(std::format("TLS: {}", said(set)));
    return Secure([side](mcpplibs::os::ipc::connection connection)
                      -> std::expected<std::unique_ptr<Stream>, std::string> {
        auto stream = std::make_unique<Secured>(std::move(connection), side);
        if (auto shaken = stream->handshake(); !shaken) {
            stream->shutdown();
            return std::unexpected(shaken.error());
        }
        return std::unique_ptr<Stream>(std::move(stream));
    });
}

std::expected<std::unique_ptr<Stream>, std::string>
connect(mcpplibs::os::ipc::connection connection, std::string_view host, const Trust& trust,
        std::chrono::milliseconds patience) {
    initialise();
    auto side = std::make_shared<Side>();
    side->patience = patience;
    side->host = std::string(host);
    if (side->random.seeded != 0)
        return std::unexpected(
            std::format("TLS: the random generator: {}", said(side->random.seeded)));
    if (const int set =
            mbedtls_ssl_config_defaults(&side->config, ssl_macros::MBEDTLS_SSL_IS_CLIENT,
                                        ssl_macros::MBEDTLS_SSL_TRANSPORT_STREAM,
                                        ssl_macros::MBEDTLS_SSL_PRESET_DEFAULT);
        set != 0)
        return std::unexpected(std::format("TLS: {}", said(set)));
    mbedtls_ssl_conf_rng(&side->config, Random::draw, &side->random);
    mbedtls_ssl_conf_alpn_protocols(&side->config, alpn);
    if (trust.verify) {
        if (const int parsed = mbedtls_x509_crt_parse(&side->chain, bytes_of(trust.authorities),
                                                      trust.authorities.size() + 1);
            parsed != 0)
            return std::unexpected(std::format("TLS: the trusted certificates: {}", said(parsed)));
        mbedtls_ssl_conf_ca_chain(&side->config, &side->chain, nullptr);
        mbedtls_ssl_conf_authmode(&side->config, ssl_macros::MBEDTLS_SSL_VERIFY_REQUIRED);
    } else {
        mbedtls_ssl_conf_authmode(&side->config, ssl_macros::MBEDTLS_SSL_VERIFY_NONE);
    }
    auto stream = std::make_unique<Secured>(std::move(connection), side);
    if (auto shaken = stream->handshake(); !shaken) {
        stream->shutdown();
        return std::unexpected(shaken.error());
    }
    return std::unique_ptr<Stream>(std::move(stream));
}

std::expected<Link, std::string> open(std::string_view address, Trust trust, SocketLimits limits) {
    constexpr std::string_view scheme = "wss://";
    if (!address.starts_with(scheme))
        return std::unexpected(std::format("`{}` is no WebSocket's address under TLS: wss://HOST:PORT/PATH", address));
    const std::string_view rest = address.substr(scheme.size());
    const auto slash = rest.find('/');
    const std::string host(rest.substr(0, slash)),
        target(slash == std::string_view::npos ? std::string_view("/") : rest.substr(slash));
    const auto at = mcpplibs::os::net::endpoint::parse(host);
    if (!at)
        return std::unexpected(
            std::format("`{}` is no `HOST:PORT` of numbers ({})", host, at.error().message()));
    return Link::opening([at = *at, host, target, trust = std::move(trust),
                          limits]() -> std::expected<Socket, std::string> {
        auto connection = mcpplibs::os::net::connect(at);
        if (!connection)
            return std::unexpected(
                std::format("no connection to {}: {}", host, connection.error().message()));
        auto secured = connect(std::move(*connection), host.substr(0, host.rfind(':')), trust);
        if (!secured) return std::unexpected(secured.error());
        auto made = Socket::connect(std::move(*secured), target, host, std::chrono::seconds(10), limits);
        if (!made) return std::unexpected(std::format("no WebSocket at {}{}: {}", host, target, made.error()));
        return made;
    });
}

}  // namespace mlibs::http::tls
