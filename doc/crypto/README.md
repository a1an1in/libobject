# Crypto Module

The crypto module provides symmetric encryption, hashing, public-key
operations and key exchange primitives without external crypto libraries.

## Features

- Symmetric encryption: AES-CBC / AES-CTR (`Skcipher`, `Ctr(Aes)`)
- Hashing: SHA-1 / SHA-256 / SHA-512, HMAC-SHA256/512
- Signatures: Ed25519, RSA PKCS#1 v1.5 (`Sign` facade)
- Asymmetric encryption: RSA PKCS#1 v1.5 (`AkcipherRsa`)
- Key exchange: X25519 / curve25519

## Asymmetric encryption: RSA

`AkcipherRsa` implements RSAES-PKCS1-v1_5:

- key generation: two primes via `bn_prime`, public exponent `65537`,
  private exponent via binary extended GCD;
- `encrypt` uses the public key, `decrypt` uses the private key;
- maximum plaintext length is `n_len - 11` bytes;
- keys are held by the cipher object; `get_public_key` /
  `get_private_key` return pointers valid for the cipher lifetime.

```c
#include <libobject/crypto/AkcipherRsa.h>

Akcipher *cipher = object_new(allocator, "AkcipherRsa", NULL);
uint8_t enc[512], dec[512];
uint32_t enc_len = sizeof(enc), dec_len = sizeof(dec);
const char *msg = "hello rsa";

cipher->generate_keys(cipher, 1024);
cipher->encrypt(cipher, AKCIPHER_KEY_TYPE_PUBLIC,
                (const u8 *)msg, strlen(msg), enc, &enc_len);
cipher->decrypt(cipher, AKCIPHER_KEY_TYPE_PRIVATE,
                enc, enc_len, dec, &dec_len);
```

Notes:

- `Akcipher` is for **encryption/decryption**, not signatures.
- DSA is a signature algorithm, so `AkcipherDsa` cannot provide
  meaningful `encrypt/decrypt`; use the `Sign` facade for DSA-like
  signature work instead.
- RSA signatures are also handled by `Sign` (`rsa-sha256` /
  `rsa-sha512`), not by `AkcipherRsa`.

## Example

```c
#include "crypto.h"

int main(void)
{
    /* See tests/crypto/ for concrete examples. */
    return 0;
}
```
