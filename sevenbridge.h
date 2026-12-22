#ifndef SEVENBRIDGE_H
#define SEVENBRIDGE_H

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif
#include "php.h"

#if PHP_VERSION_ID < 80500 || PHP_MAJOR_VERSION > 9
#error "Build SevenBridge with PHP 8.5+ or a PHP 9.x development kit"
#endif

#define SEVENBRIDGE_VERSION "1.2.0"
extern unsigned int sevenbridge_php7_minor;

zend_result sevenbridge_register_aliases(void);
zend_result sevenbridge_register_standard(void);
zend_result sevenbridge_register_arguments(void);
const char *sevenbridge_argument_target(zend_string *name, uint32_t argc);
bool sevenbridge_iconv_encoding(zval *name);
zend_result sevenbridge_register_methods(void);
zend_result sevenbridge_register_optional(void);
zend_result sevenbridge_register_runtime(int number);
void sevenbridge_filters(bool enable);
void sevenbridge_method_arguments(bool enable);
void sevenbridge_language_start(void);
void sevenbridge_language_stop(void);
zend_result sevenbridge_register_modules(int number);
bool sevenbridge_self_test(size_t width);
zend_function *sevenbridge_internal(const char *name);
void sevenbridge_strip_line(zval *result, zval *line, zend_string *allow, zend_long *state);
zend_result sevenbridge_register_missing(const zend_function_entry *entries);
zend_string *sevenbridge_pattern(zend_string *pattern, const char *flags);
void sevenbridge_replace(zval *return_value, zend_string *regex, zend_string *subject, zval *value);
void sevenbridge_split(zval *return_value, zend_string *regex, zend_string *subject, zend_long limit, bool mb);

ZEND_BEGIN_MODULE_GLOBALS(sevenbridge)
    zend_string *subject;
    zend_string *regex;
    zend_long offset;
    zval regs;
    char options[8];
    HashTable streams;
    HashTable cursors;
    zval runtime;
    bool loading;
    bool oci_debug;
    uint32_t lambda_id;
ZEND_END_MODULE_GLOBALS(sevenbridge)

ZEND_EXTERN_MODULE_GLOBALS(sevenbridge)
#define SB_G(name) ZEND_MODULE_GLOBALS_ACCESSOR(sevenbridge, name)

PHP_FUNCTION(sb_mb_regex_encoding);
PHP_FUNCTION(sb_mb_regex_set_options);
PHP_FUNCTION(sb_mb_ereg);
PHP_FUNCTION(sb_mb_eregi);
PHP_FUNCTION(sb_mb_ereg_match);
PHP_FUNCTION(sb_mb_ereg_replace);
PHP_FUNCTION(sb_mb_eregi_replace);
PHP_FUNCTION(sb_mb_ereg_replace_callback);
PHP_FUNCTION(sb_mb_split);
PHP_FUNCTION(sb_mb_ereg_search_init);
PHP_FUNCTION(sb_mb_ereg_search);
PHP_FUNCTION(sb_mb_ereg_search_regs);
PHP_FUNCTION(sb_mb_ereg_search_pos);
PHP_FUNCTION(sb_mb_ereg_search_getregs);
PHP_FUNCTION(sb_mb_ereg_search_getpos);
PHP_FUNCTION(sb_mb_ereg_search_setpos);

PHP_FUNCTION(mcrypt_create_iv);
PHP_FUNCTION(mcrypt_get_block_size);
PHP_FUNCTION(mcrypt_get_key_size);
PHP_FUNCTION(mcrypt_encrypt);
PHP_FUNCTION(mcrypt_decrypt);
PHP_FUNCTION(__legacy_posix2pcre);
PHP_FUNCTION(ereg);
PHP_FUNCTION(eregi);
PHP_FUNCTION(ereg_replace);
PHP_FUNCTION(eregi_replace);
PHP_FUNCTION(split);
PHP_FUNCTION(spliti);
PHP_FUNCTION(__legacy_strftime);
PHP_FUNCTION(safe_strftime);
PHP_FUNCTION(safe_gmstrftime);
PHP_FUNCTION(__legacy_mktime);
PHP_FUNCTION(safe_mktime);
PHP_FUNCTION(safe_gmmktime);

#endif
