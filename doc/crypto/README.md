# Crypto Module

The crypto module provides symmetric encryption, hashing, public-key
operations and key exchange primitives without external crypto libraries.

## Features

- Symmetric encryption: AES-CBC / AES-CTR (`Skcipher`, `Ctr(Aes)`)
- Hashing: SHA-1 / SHA-256 / SHA-512, HMAC-SHA256/512
- Signatures: Ed25519, RSA PKCS#1 v1.5, DSA (`Sign` facade)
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
  meaningful `encrypt/decrypt`; use the `Sign` facade for DSA instead.
- RSA signatures are also handled by `Sign` (`rsa-sha256` /
  `rsa-sha512`), not by `AkcipherRsa`.

## Signatures: DSA

DSA is exposed through the `Sign` facade with algorithm names
`dsa-sha1` and `dsa-sha256`. It is signature-only; there is no
`AkcipherDsa.encrypt/decrypt`.

- domain parameters `p`, `q`, `g` and the key are supplied by the caller;
- public key: `y`; private key: `x`; all values are big-endian byte strings;
- signature format: raw `r || s`, each `q_len` bytes, big-endian;
- the digest is truncated to the leftmost `q_len` bytes per FIPS 186;
- signing picks a random `k` in `[1, q-1]`.

```c
#include <libobject/crypto/Sign.h>

Sign *sign = object_new(allocator, "Sign", NULL);
sign_key_t key;
uint8_t sig[256];
int sig_len = sizeof(sig);

sign->set_alg(sign, "dsa-sha256");

/* 私钥签名 */
key.type = SIGN_KEY_DSA_PRIVATE;
key.p = p; key.p_len = p_len;
key.q = q; key.q_len = q_len;
key.g = g; key.g_len = g_len;
key.x = x; key.x_len = x_len;
sign->sign(sign, &key, msg, msg_len, sig, &sig_len);

/* 公钥验签 */
key.type = SIGN_KEY_DSA_PUBLIC;
key.y = y; key.y_len = y_len;
sign->verify(sign, &key, msg, msg_len, sig, sig_len);
```

## Example

```c
#include "crypto.h"

int main(void)
{
    /* See tests/crypto/ for concrete examples. */
    return 0;
}
```
