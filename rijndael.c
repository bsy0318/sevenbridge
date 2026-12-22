#include "sevenbridge.h"
#include "ext/random/php_random_csprng.h"

typedef struct {
    uint8_t keys[15 * 32];
    size_t width;
    size_t rounds;
} rijndael_ctx;

static uint8_t xtime(uint8_t x)
{
    return (uint8_t)((x << 1) ^ (0x1b & -(x >> 7)));
}

static uint8_t product(uint8_t a, uint8_t b)
{
    uint8_t result = 0;
    for (int i = 0; i < 8; i++) {
        result ^= a & -(b & 1);
        a = xtime(a);
        b >>= 1;
    }
    return result;
}

static uint8_t inverse(uint8_t a)
{
    uint8_t r = a;
    for (int i = 0; i < 6; i++) {
        r = product(product(r, r), a);
    }
    return product(r, r);
}

static uint8_t rotl8(uint8_t x, unsigned int bits)
{
    return (uint8_t)((x << bits) | (x >> (8 - bits)));
}

static uint8_t sub_byte(uint8_t x)
{
    uint8_t a = inverse(x);
    return a ^ rotl8(a, 1) ^ rotl8(a, 2) ^ rotl8(a, 3) ^ rotl8(a, 4) ^ 0x63;
}

static uint8_t inv_sub_byte(uint8_t x)
{
    return inverse(rotl8(x, 1) ^ rotl8(x, 3) ^ rotl8(x, 6) ^ 0x05);
}

static void expand_key(rijndael_ctx *ctx, zend_string *key, size_t width)
{
    size_t size = ZSTR_LEN(key);
    ctx->width = width;
    ctx->rounds = MAX(width, size) / 4 + 6;
    memcpy(ctx->keys, ZSTR_VAL(key), size);
    uint8_t rcon = 1, t[4];
    for (size_t i = size; i < (ctx->rounds + 1) * width; i += 4) {
        memcpy(t, ctx->keys + i - 4, 4);
        if (i % size == 0) {
            uint8_t first = t[0];
            t[0] = sub_byte(t[1]) ^ rcon;
            t[1] = sub_byte(t[2]);
            t[2] = sub_byte(t[3]);
            t[3] = sub_byte(first);
            rcon = xtime(rcon);
        } else if (size == 32 && i % size == 16) {
            for (size_t j = 0; j < 4; j++) t[j] = sub_byte(t[j]);
        }
        for (size_t j = 0; j < 4; j++) ctx->keys[i + j] = ctx->keys[i + j - size] ^ t[j];
    }
    ZEND_SECURE_ZERO(t, sizeof(t));
}

static void mix_columns(uint8_t *block, size_t width, bool decrypt)
{
    for (size_t i = 0; i < width; i += 4) {
        uint8_t *a = block + i;
        if (decrypt) {
            uint8_t u = xtime(xtime(a[0] ^ a[2]));
            uint8_t v = xtime(xtime(a[1] ^ a[3]));
            a[0] ^= u;
            a[2] ^= u;
            a[1] ^= v;
            a[3] ^= v;
        }
        uint8_t first = a[0], sum = a[0] ^ a[1] ^ a[2] ^ a[3];
        a[0] ^= sum ^ xtime(a[0] ^ a[1]);
        a[1] ^= sum ^ xtime(a[1] ^ a[2]);
        a[2] ^= sum ^ xtime(a[2] ^ a[3]);
        a[3] ^= sum ^ xtime(a[3] ^ first);
    }
}

static void crypt_block(const rijndael_ctx *ctx, uint8_t *block, bool decrypt)
{
    static const uint8_t shifts[2][4] = {{0, 4, 8, 12}, {0, 4, 12, 16}};
    const size_t width = ctx->width;
    const uint8_t *shift = shifts[width == 32];
    const uint8_t *key = ctx->keys + (decrypt ? ctx->rounds * width : 0);
    uint8_t tmp[32];
    for (size_t i = 0; i < width; i++) block[i] ^= key[i];
    for (size_t round = 1; round <= ctx->rounds; round++) {
        for (size_t i = 0; i < width; i++) {
            size_t offset = shift[i % 4];
            size_t src = (i + (decrypt ? width - offset : offset)) % width;
            tmp[i] = decrypt ? inv_sub_byte(block[src]) : sub_byte(block[src]);
        }
        if (!decrypt && round < ctx->rounds) mix_columns(tmp, width, false);
        key = ctx->keys + (decrypt ? ctx->rounds - round : round) * width;
        for (size_t i = 0; i < width; i++) block[i] = tmp[i] ^ key[i];
        if (decrypt && round < ctx->rounds) mix_columns(block, width, true);
    }
    ZEND_SECURE_ZERO(tmp, sizeof(tmp));
}

bool sevenbridge_self_test(size_t width)
{
    static const uint8_t aes_zero[] = {
        0x66, 0xe9, 0x4b, 0xd4, 0xef, 0x8a, 0x2c, 0x3b, 0x88, 0x4c, 0xfa, 0x59, 0xca, 0x34, 0x2b, 0x2e
    };
    uint8_t zero[32] = {0}, block[32] = {0};
    rijndael_ctx ctx = {0};
    zend_string *key = zend_string_init((char *)zero, 16, false);
    expand_key(&ctx, key, width);
    zend_string_release(key);
    crypt_block(&ctx, block, false);
    bool valid = width == 16 ? memcmp(aes_zero, block, 16) == 0 : memcmp(zero, block, width) != 0;
    crypt_block(&ctx, block, true);
    ZEND_SECURE_ZERO(&ctx, sizeof(ctx));
    return valid && memcmp(block, zero, width) == 0;
}

static size_t block_size(zend_string *cipher, zend_string *mode)
{
    if (!cipher || !mode || (!zend_string_equals_literal_ci(mode, "cbc") &&
                             !zend_string_equals_literal_ci(mode, "ecb"))) return 0;
    if (zend_string_equals_literal_ci(cipher, "rijndael-128") ||
        zend_string_equals_literal_ci(cipher, "aes")) return 16;
    if (zend_string_equals_literal_ci(cipher, "rijndael-192")) return 24;
    if (zend_string_equals_literal_ci(cipher, "rijndael-256")) return 32;
    return 0;
}

PHP_FUNCTION(mcrypt_get_block_size)
{
    zend_string *cipher, *mode;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_STR_OR_NULL(cipher)
        Z_PARAM_STR_OR_NULL(mode)
    ZEND_PARSE_PARAMETERS_END();
    size_t size = block_size(cipher, mode);
    if (!size) RETURN_FALSE;
    RETURN_LONG(size);
}

PHP_FUNCTION(mcrypt_get_key_size)
{
    zend_string *cipher, *mode;
    ZEND_PARSE_PARAMETERS_START(2, 2)
        Z_PARAM_STR_OR_NULL(cipher)
        Z_PARAM_STR_OR_NULL(mode)
    ZEND_PARSE_PARAMETERS_END();
    if (!block_size(cipher, mode)) RETURN_FALSE;
    RETURN_LONG(32);
}

PHP_FUNCTION(mcrypt_create_iv)
{
    zend_long size, source = 1;
    ZEND_PARSE_PARAMETERS_START(1, 2)
        Z_PARAM_LONG(size)
        Z_PARAM_OPTIONAL
        Z_PARAM_LONG(source)
    ZEND_PARSE_PARAMETERS_END();
    if (size < 1 || size > 1048576) RETURN_FALSE;
    zend_string *iv = zend_string_alloc(size, false);
    if (php_random_bytes_throw(ZSTR_VAL(iv), size) != SUCCESS) {
        zend_string_release(iv);
        RETURN_THROWS();
    }
    ZSTR_VAL(iv)[size] = '\0';
    RETURN_STR(iv);
}

static void legacy_crypt(INTERNAL_FUNCTION_PARAMETERS, bool decrypt)
{
    if (EX(func)->common.scope) {
        zend_function *fn = decrypt ? zend_fetch_function_str(ZEND_STRL("mcrypt_decrypt"))
                                    : zend_fetch_function_str(ZEND_STRL("mcrypt_encrypt"));
        if (!fn || fn->type != ZEND_INTERNAL_FUNCTION || fn->internal_function.handler != EX(func)->internal_function.handler) {
            RETURN_FALSE;
        }
    }
    zend_string *cipher, *key, *data, *mode, *iv = NULL;
    ZEND_PARSE_PARAMETERS_START(4, 5)
        Z_PARAM_STR_OR_NULL(cipher)
        Z_PARAM_STR_OR_NULL(key)
        Z_PARAM_STR_OR_NULL(data)
        Z_PARAM_STR_OR_NULL(mode)
        Z_PARAM_OPTIONAL
        Z_PARAM_STR_OR_NULL(iv)
    ZEND_PARSE_PARAMETERS_END();
    size_t width = block_size(cipher, mode);
    if (!width || !key || !data) RETURN_FALSE;
    if (ZSTR_LEN(key) != 16 && ZSTR_LEN(key) != 24 && ZSTR_LEN(key) != 32) RETURN_FALSE;
    bool cbc = zend_string_equals_literal_ci(mode, "cbc");
    if (cbc && (!iv || ZSTR_LEN(iv) != width)) RETURN_FALSE;
    if (!cbc && !decrypt && zend_ini_long(ZEND_STRL("sevenbridge.allow_ecb_encrypt"), false) != 1) {
        php_error_docref(NULL, E_WARNING, "ECB encryption is disabled by sevenbridge.allow_ecb_encrypt");
        RETURN_FALSE;
    }
    size_t len = ZSTR_LEN(data);
    if (len == 0) RETURN_EMPTY_STRING();
    size_t pad = (width - len % width) % width;
    if ((decrypt && pad) || len > ZSTR_MAX_LEN - pad) RETURN_FALSE;

    zend_string *out = zend_string_alloc(len + pad, false);
    uint8_t *dst = (uint8_t *)ZSTR_VAL(out);
    const uint8_t *src = (const uint8_t *)ZSTR_VAL(data);
    const uint8_t *prev = cbc ? (const uint8_t *)ZSTR_VAL(iv) : NULL;
    memcpy(dst, src, len);
    memset(dst + len, 0, pad + 1);
    rijndael_ctx ctx = {0};
    expand_key(&ctx, key, width);
    for (size_t offset = 0; offset < len; offset += width) {
        uint8_t *block = dst + offset;
        if (cbc && !decrypt) {
            for (size_t i = 0; i < width; i++) block[i] ^= prev[i];
        }
        crypt_block(&ctx, block, decrypt);
        if (cbc && decrypt) {
            for (size_t i = 0; i < width; i++) block[i] ^= prev[i];
        }
        if (cbc) prev = decrypt ? src + offset : block;
    }
    ZEND_SECURE_ZERO(&ctx, sizeof(ctx));
    RETURN_STR(out);
}

PHP_FUNCTION(mcrypt_encrypt) { legacy_crypt(INTERNAL_FUNCTION_PARAM_PASSTHRU, false); }
PHP_FUNCTION(mcrypt_decrypt) { legacy_crypt(INTERNAL_FUNCTION_PARAM_PASSTHRU, true); }
