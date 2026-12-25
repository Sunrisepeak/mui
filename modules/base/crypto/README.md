# mlibs.crypto

Keys, signatures and authenticated encryption for every program, over libsodium. Label: **preview**. Nothing here is a cryptographic construction of its own.

```cpp
import mlibs.crypto;
namespace crypto = mlibs::crypto;

auto identity = crypto::SigningKey::generate();               // or crypto::load({"mstudio", "alice"})
auto signature = identity.sign(manifest);
if (auto checked = crypto::verify(identity.public_key(), manifest, signature); !checked)
    report(checked.error().text());

auto key = crypto::AeadKey::generate();
auto sealed = crypto::seal(key, message, associated);          // nonce, ciphertext, tag
auto opened = crypto::open(key, sealed, associated);           // or why not
crypto::store(identity, {"mstudio", "alice"});                 // the system keyring keeps its seed
```

- **Identity**: Ed25519, deterministic signatures (RFC 8032), private keys in the system keyring (Keychain, Credential Manager, Secret Service).
- **Sealing**: XChaCha20-Poly1305 under a random nonce; `encrypt`/`decrypt` with the caller's nonce for ChaCha20-Poly1305 (RFC 8439) or XChaCha20-Poly1305.
- **Errors** have a code (`refused`, `malformed`, `unavailable`, `not_found`, `failed`) and a sentence that says what to do. Secret bytes are held once, never copied and wiped.
- **Channel** (feature `noise`, `mlibs.crypto.noise`): `Noise_XX_25519_ChaChaPoly_SHA256` by Noise-C; each side learns the other's key, which may be an Ed25519 identity converted (`StaticKey::from_identity`, `channel_key`). Other patterns are refused.
- **Evidence**: RFC 8032 and RFC 8439 vectors, Wycheproof's Ed25519, AEAD and conversion cases, cacophony's XX vectors (`tests/data`, Apache-2.0 and Unlicense).

```cpp
auto handshake = noise::Handshake::initiator(noise::StaticKey::from_identity(identity));
send(*handshake->write()); handshake->read(receive()); send(*handshake->write());
if (handshake->remote_key() != noise::channel_key(expected)) return;
auto channel = handshake->split();                             // channel->seal / channel->open
```

A package of its own because it takes third-party cryptography. An agent signs and opens channels through the catalog of the program that holds the key. Limits: no keyring on the Web; Noise revision 30 (no pre-shared keys).

Run `mcpp test -p mlibs.crypto`.
