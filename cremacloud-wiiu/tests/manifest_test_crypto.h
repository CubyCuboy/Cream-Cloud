#pragma once
/* Host-only implementation of the tiny mbedcrypto PK/SHA API surface used by
 * the production verifier. Actual native public-key crypto, not a fake
 * successful signature. None of this header is included in the Wii U build. */
#define CC_MANIFEST_TEST_CRYPTO 1
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define MBEDTLS_PK_RSA 1
#define MBEDTLS_RSA_PKCS_V15 0
#define MBEDTLS_MD_SHA256 6
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <wincrypt.h>
typedef struct { BCRYPT_KEY_HANDLE key;bool rsa;int padding,md; } mbedtls_pk_context;
static void mbedtls_pk_init(mbedtls_pk_context *p){memset(p,0,sizeof(*p));p->padding=-1;}
static void mbedtls_pk_free(mbedtls_pk_context *p){if(p->key)BCryptDestroyKey(p->key);p->key=NULL;}
static int mbedtls_pk_parse_public_key(mbedtls_pk_context *p,const unsigned char *der,size_t len){
    CERT_PUBLIC_KEY_INFO *info=NULL;DWORD bytes=0;
    if(!CryptDecodeObjectEx(X509_ASN_ENCODING,X509_PUBLIC_KEY_INFO,der,(DWORD)len,CRYPT_DECODE_ALLOC_FLAG,NULL,&info,&bytes))return -1;
    p->rsa=!strcmp(info->Algorithm.pszObjId,szOID_RSA_RSA);
    BOOL ok=CryptImportPublicKeyInfoEx2(X509_ASN_ENCODING,info,0,NULL,&p->key);LocalFree(info);return ok?0:-1;
}
static int mbedtls_pk_get_type(const mbedtls_pk_context *p){return p->rsa&&p->key?MBEDTLS_PK_RSA:0;}
static size_t mbedtls_pk_get_bitlen(const mbedtls_pk_context *p){DWORD n=0,out=0;if(BCryptGetProperty(p->key,BCRYPT_KEY_LENGTH,(PUCHAR)&n,sizeof(n),&out,0)!=0)return 0;return n;}
#define mbedtls_pk_rsa(p) (&(p))
static void mbedtls_rsa_set_padding(mbedtls_pk_context *p,int padding,int md){p->padding=padding;p->md=md;}
static int mbedtls_pk_verify(mbedtls_pk_context *p,int md,const unsigned char *hash,size_t hash_len,const unsigned char *sig,size_t sig_len){
    if(p->padding!=MBEDTLS_RSA_PKCS_V15||p->md!=MBEDTLS_MD_SHA256||md!=MBEDTLS_MD_SHA256||hash_len!=32||sig_len!=384)return -1;
    BCRYPT_PKCS1_PADDING_INFO info={BCRYPT_SHA256_ALGORITHM};
    return BCryptVerifySignature(p->key,&info,(PUCHAR)hash,(ULONG)hash_len,(PUCHAR)sig,(ULONG)sig_len,BCRYPT_PAD_PKCS1)==0?0:-1;
}
static int mbedtls_sha256_ret(const unsigned char *data,size_t n,unsigned char *out,int sha224){
    if(sha224)return -1;BCRYPT_ALG_HANDLE a=NULL;BCRYPT_HASH_HANDLE h=NULL;
    int ok=BCryptOpenAlgorithmProvider(&a,BCRYPT_SHA256_ALGORITHM,NULL,0)==0&&
        BCryptCreateHash(a,&h,NULL,0,NULL,0,0)==0&&BCryptHashData(h,(PUCHAR)data,(ULONG)n,0)==0&&BCryptFinishHash(h,out,32,0)==0;
    if(h)BCryptDestroyHash(h);if(a)BCryptCloseAlgorithmProvider(a,0);return ok?0:-1;
}
#else
#include <openssl/evp.h>
#include <openssl/rsa.h>
#include <openssl/x509.h>
typedef struct {EVP_PKEY *key;int padding,md;} mbedtls_pk_context;
static void mbedtls_pk_init(mbedtls_pk_context *p){memset(p,0,sizeof(*p));p->padding=-1;}
static void mbedtls_pk_free(mbedtls_pk_context *p){EVP_PKEY_free(p->key);p->key=NULL;}
static int mbedtls_pk_parse_public_key(mbedtls_pk_context *p,const unsigned char *der,size_t len){
    const unsigned char *cursor=der;p->key=d2i_PUBKEY(NULL,&cursor,(long)len);return p->key&&cursor==der+len?0:-1;
}
static int mbedtls_pk_get_type(const mbedtls_pk_context *p){return p->key&&EVP_PKEY_base_id(p->key)==EVP_PKEY_RSA?MBEDTLS_PK_RSA:0;}
static size_t mbedtls_pk_get_bitlen(const mbedtls_pk_context *p){return p->key?(size_t)EVP_PKEY_bits(p->key):0;}
#define mbedtls_pk_rsa(p) (&(p))
static void mbedtls_rsa_set_padding(mbedtls_pk_context *p,int padding,int md){p->padding=padding;p->md=md;}
static int mbedtls_pk_verify(mbedtls_pk_context *p,int md,const unsigned char *hash,size_t hash_len,const unsigned char *sig,size_t sig_len){
    if(p->padding!=MBEDTLS_RSA_PKCS_V15||p->md!=MBEDTLS_MD_SHA256||md!=MBEDTLS_MD_SHA256||hash_len!=32||sig_len!=384)return -1;
    EVP_PKEY_CTX *ctx=EVP_PKEY_CTX_new(p->key,NULL);
    bool ok=ctx&&EVP_PKEY_verify_init(ctx)>0&&EVP_PKEY_CTX_set_rsa_padding(ctx,RSA_PKCS1_PADDING)>0&&EVP_PKEY_CTX_set_signature_md(ctx,EVP_sha256())>0&&EVP_PKEY_verify(ctx,sig,sig_len,hash,hash_len)==1;
    EVP_PKEY_CTX_free(ctx);return ok?0:-1;
}
static int mbedtls_sha256_ret(const unsigned char *data,size_t n,unsigned char *out,int sha224){unsigned len=0;return !sha224&&EVP_Digest(data,n,out,&len,EVP_sha256(),NULL)==1&&len==32?0:-1;}
#endif
