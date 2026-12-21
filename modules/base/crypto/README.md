# mlibs.crypto

Keys, signatures and authenticated encryption for every program of the repository, over libsodium (mwrap's collection). An identity is an Ed25519 key. Its signatures are deterministic: the same key and message give the same bytes, so an audit can replay them. Data is sealed with XChaCha20-Poly1305 under a random nonce. A private key is kept in the system's keyring (`mcpplibs.os`: Keychain, Credential Manager, the Secret Service). Secret bytes are held once, moved and never copied, and wiped when they go. Nothing here is a cryptographic construction of its own (D-376): the primitives are libsodium's, and the feature `noise` is Noise's XX handshake by Noise-C.

```cpp
import mlibs.crypto;
namespace crypto = mlibs::crypto;

auto identity = crypto::SigningKey::generate();               // or crypto::load({"mstudio", "alice"})
auto signature = identity.sign(manifest);
if (auto checked = crypto::verify(identity.public_key(), manifest, signature); !checked)
    report(checked.error().text());                           // "refused: the signature is not this key's …"

auto key = crypto::AeadKey::generate();
auto sealed = crypto::seal(key, message, associated);          // nonce, ciphertext, tag
auto opened = crypto::open(key, sealed, associated);           // or why not
crypto::store(identity, {"mstudio", "alice"});                 // the system keeps its seed
```

Every operation's failure is an `Error` with a code (`refused`, `malformed`, `unavailable`, `not_found`, `failed`) and a sentence that says what to do: an altered message is `refused`, a nonce of the wrong size `malformed` (with the size it takes), a keyring that is locked or missing `unavailable` (ask the person to unlock it, or keep the key elsewhere). L0 is `seal`/`open` and `sign`/`verify`. L3 is `encrypt`/`decrypt` with the caller's nonce, for ChaCha20-Poly1305 as RFC 8439 has it (12-byte nonces, a counter's) or XChaCha20-Poly1305.

The feature `noise` (`import mlibs.crypto.noise;`, D-365) is a channel. Two parties, each with a static Curve25519 key, run XX's three messages and come out knowing each other's key, with a cipher state each way. A static key can be the one an Ed25519 identity converts to (`StaticKey::from_identity`), so the key that signs is the party of the channel. A peer is checked against the identity expected with `channel_key(identity)`. The protocol is `Noise_XX_25519_ChaChaPoly_SHA256` by default; XX with Curve25519 and the other ciphers and hashes is taken too, any other pattern refused.

```cpp
import mlibs.crypto.noise;
namespace noise = mlibs::crypto::noise;

auto handshake = noise::Handshake::initiator(noise::StaticKey::from_identity(identity));
send(*handshake->write());                 // → e
handshake->read(receive());                // ← e, ee, s, es
send(*handshake->write());                 // → s, se
if (handshake->remote_key() != noise::channel_key(expected)) return;   // not who we meant
auto channel = handshake->split();
send(*channel->seal(bytes));  auto reply = channel->open(receive());
```

It is a package of its own (D-355): identity, remote collaboration and packaging sign and seal with one contract over third-party cryptography, which `mlibs.utils` (the standard library alone) cannot take.

## Agent surface

An identity is a key. The library has no catalog of its own: an agent signs, verifies and opens channels through the catalog of the program that holds the key (magent's identities and remote sessions, mstudio's packages). Its refusals are sentences that say what was wrong and what to do, so a program can pass them on as they are.

## State

Preview. Done:
- Ed25519 keys (from a seed or the random source), deterministic signatures, verification refusing what is forged, altered or not canonical; RFC 8032's vectors (§7.1: 1, 2, 3, SHA(abc)) and Wycheproof's 210 Ed25519 cases (117 valid verify, 64 invalid refused, 29 acceptable either way).
- ChaCha20-Poly1305 and XChaCha20-Poly1305: Wycheproof's 325 and 315 cases (every valid ciphertext and tag equal and opened back, every invalid one refused), RFC 8439's vector; `seal`/`open` under a random nonce, refusing a changed byte, other associated data or another key.
- The keyring: a key's seed kept, loaded back and forgotten; where there is no store (this machine's session reaches no Secret Service; the Web), `unavailable` with its reason. The store path itself waits for a session that has one (a desktop session, macOS, Windows: the platforms' CI rows).
- Noise XX (feature `noise`): cacophony's eight `Noise_XX_25519` vectors byte for byte (handshake messages, the handshake hash, transport), a channel between two identities with each side's `remote_key` the other's `channel_key`, a changed handshake or transport message and a replayed one refused, another pattern refused; Wycheproof's 34 Ed25519-to-X25519 conversions (the valid ones equal, the invalid ones refused).
- Under gcc 16.1 and llvm 23.1.3; on the Web (wasm32-emscripten) everything but the files of vectors, which node cannot reach.

Known limits: on the Web there is no keyring; keeping a key in the origin's storage (OPFS, weaker than a keyring) waits for mcpplibs.os's Web storage (D-378). Noise-C implements Noise revision 30: XX is the same as today's, its pre-shared keys are not, and none are offered here.

Test data: `tests/data/wycheproof` (C2SP/wycheproof at cb2308fa, `testvectors_v1`: Ed25519, ChaCha20-Poly1305, XChaCha20-Poly1305 and Ed25519-to-X25519, unchanged; Apache-2.0) and `tests/data/cacophony-xx.json` (cacophony at 8ee9d41e, its eight `Noise_XX_25519` vectors, each object unchanged; Unlicense).

Run `mcpp test -p mlibs.crypto`.
