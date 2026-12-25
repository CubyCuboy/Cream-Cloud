#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifndef CC_MANIFEST_TEST_CRYPTO
#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <mbedtls/sha256.h>
#endif

enum { CC_MANIFEST_SHA_BYTES=32, CC_MANIFEST_RSA_BYTES=384 };
typedef struct {const unsigned char *der;size_t size;const char *id;} CcManifestKey;
static inline void cc_manifest_hex(const unsigned char hash[CC_MANIFEST_SHA_BYTES],char out[65]){
    const char digits[]="0123456789abcdef";
    for(unsigned i=0;i<CC_MANIFEST_SHA_BYTES;i++){
        out[i*2]=digits[hash[i]>>4];out[i*2+1]=digits[hash[i]&15u];
    }out[64]=0;
}
/* RSA3072 PKCS#1 v1.5 SHA-256 (RS256), using mbedcrypto's audited PK API.
 * Pin the exact SPKI digest as well as its envelope keyId. Never parse an
 * attacker-supplied public key or negotiate a different algorithm. */
static inline bool cc_manifest_verify_signature(const CcManifestKey *key,const unsigned char *payload,size_t size,
        const unsigned char signature[CC_MANIFEST_RSA_BYTES],unsigned char fingerprint[CC_MANIFEST_SHA_BYTES]){
    if(!key||!key->der||!key->size||!key->id||!payload||!size||!signature)return false;
    unsigned char key_hash[CC_MANIFEST_SHA_BYTES];char id[65];
    if(mbedtls_sha256_ret(key->der,key->size,key_hash,0)!=0)return false;
    cc_manifest_hex(key_hash,id);if(strcmp(id,key->id))return false;
    if(mbedtls_sha256_ret(payload,size,fingerprint,0)!=0)return false;
    mbedtls_pk_context pk;mbedtls_pk_init(&pk);
    bool ok=mbedtls_pk_parse_public_key(&pk,key->der,key->size)==0&&
        mbedtls_pk_get_type(&pk)==MBEDTLS_PK_RSA&&mbedtls_pk_get_bitlen(&pk)==3072;
    if(ok){
        mbedtls_rsa_set_padding(mbedtls_pk_rsa(pk),MBEDTLS_RSA_PKCS_V15,MBEDTLS_MD_SHA256);
        ok=mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,fingerprint,CC_MANIFEST_SHA_BYTES,signature,CC_MANIFEST_RSA_BYTES)==0;
    }
    mbedtls_pk_free(&pk);return ok;
}
