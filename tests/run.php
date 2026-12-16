<?php
require __DIR__ . '/compat.php';
$shared = $checks;
set_error_handler(function ($level, $message) {
    if ($level === E_DEPRECATED && PHP_VERSION_ID >= 80600 && str_starts_with($message, 'Function mb_')) {
        return true;
    }
    throw new ErrorException($message, 0, $level);
});

same(false, set_magic_quotes_runtime(true), 'magic quotes disabled');
same(false, function_exists('create_function'), 'no dynamic code execution');
$object = new class {
    private $private = 'hidden';
    protected $protected = 2;
    public $visible = 3;
};
same('visible', each($object)['key'], 'public properties');
same(false, each($object), 'no private properties');
$regs = ['old'];
same(false, mbereg('z', 'a', $regs), 'no match');
same([], $regs, 'PHP 7.4 registers on miss');
same(1, mbereg('^', 'a', $regs), 'empty match');
same([false], $regs, 'empty capture');
same(3, call_user_func_array('mbereg', ['abc', 'abc', &$regs]), 'dynamic call');
same(['abc'], $regs, 'dynamic references');
if ((new ReflectionFunction('mb_ereg'))->getExtensionName() === 'sevenbridge') {
    same('pr', mb_regex_set_options(), 'default options');
    same('ixpr', mb_regex_set_options('msix'), 'normalize options');
    same('pr', mb_regex_set_options('pr'), 'reset options');
    same(false, mb_regex_set_options('e'), 'reject evaluation');
    same(false, mb_ereg_replace('a', 'b', 'a', 'e'), 'no code evaluation');
    same(false, mb_regex_encoding('UTF-16'), 'unsupported encoding');
    same(false, mb_ereg("a\0b", 'abc'), 'invalid pattern');
    same(false, mb_ereg('.', "\xff"), 'invalid UTF-8');
    same(6, mb_ereg('한글', '한글', $regs), 'canonical byte count');
    same(2, mb_eregi('ab', 'AB', $regs), 'canonical insensitive match');
    same(true, mb_ereg_search_init('가나123', '\d+'), 'init numeric search');
    same(true, mb_ereg_search_setpos(-3), 'negative offset');
    same([6, 3], mb_ereg_search_pos(), 'negative offset search');
    same(false, mb_ereg_search_setpos(10), 'invalid offset');
    same(0, mb_ereg_search_getpos(), 'reset offset');
    same(['abc'], mb_split('x*', 'abc'), 'empty separator');
}
same(6, ereg('([[:alpha:]]+)([0-9]+)', 'abc123', $regs), 'ereg length');
same(['abc123', 'abc', '123'], $regs, 'ereg captures');
same(1, eregi('abc', 'ABC'), 'eregi');
same(false, ereg("ab\0c", 'ab'), 'NUL in pattern');
same(false, ereg(str_repeat('a', 65536), 'a'), 'oversized regex');
same('abc! $1', ereg_replace('([a-z]+)', '\\1! $1', 'abc'), 'replacement escaping');
same('Z', eregi_replace('abc', 90, 'ABC'), 'numeric byte');
same(['a', 'b,c'], split('[,;]', 'a;b,c', 2), 'limited split');
same(['a', 'b'], spliti('x', 'aXb'), 'case insensitive split');
same(false, split('a*', 'bbb'), 'empty separator');
same("A\0é", safe_utf8_encode("A\0\xe9"), 'Latin-1 bytes');
same("A\0\xe9?", safe_utf8_decode("A\0é한"), 'Latin-1 substitution');
same(0, safe_gmmktime(0, 0, 0, 1, 1, 70), 'UTC timestamp');
same(0, __legacy_mktime([0, 0, 0, 1, 1, 70], true), 'time helper');
same('1970-01-01 00:00:00 001 %', safe_gmstrftime('%F %T %j %%', 0), 'UTC format');
same('2000-02-29', __legacy_strftime('%F', 951782400, true), 'format helper');
date_default_timezone_set('Asia/Seoul');
same(0, safe_mktime(9, 0, 0, 1, 1, 1970), 'local timestamp');
same('09:00:00 +0900', safe_strftime('%T %z', 0), 'local format');
foreach (['utf8_encode', 'utf8_decode', 'strftime', 'gmstrftime'] as $name) {
    same(true, function_exists($name), $name);
    if (PHP_MAJOR_VERSION === 8) {
        same(false, (new ReflectionFunction($name))->getExtensionName() === 'sevenbridge', 'native ' . $name);
    }
}

$cipher = MCRYPT_RIJNDAEL_128;
$mode = MCRYPT_MODE_CBC;
$key = hex2bin('2b7e151628aed2a6abf7158809cf4f3c');
$iv = hex2bin('000102030405060708090a0b0c0d0e0f');
$plain = hex2bin('6bc1bee22e409f96e93d7e117393172a');
$encrypted = hex2bin('7649abac8119b246cee98e9b12e9197d');
same($encrypted, mcrypt_encrypt($cipher, $key, $plain, $mode, $iv), 'AES-128 CBC vector');
same($plain, Legacy_Rijndael::mcrypt_decrypt($cipher, $key, $encrypted, $mode, $iv), 'static decrypt');
same($encrypted, Legacy_Rijndael::mcrypt_encrypt($cipher, $key, $plain, $mode, $iv), 'static encrypt');
same($plain, mcrypt_decrypt($cipher, $key, hex2bin('3ad77bb40d7a3660a89ecaf32466ef97'), MCRYPT_MODE_ECB), 'old ECB data');
same(32, mcrypt_get_key_size($cipher, $mode), 'max key');
same(false, mcrypt_create_iv(0), 'zero IV size');
same(false, mcrypt_create_iv(1048577), 'oversized IV');
foreach ([16 => $cipher, 24 => MCRYPT_RIJNDAEL_192, 32 => MCRYPT_RIJNDAEL_256] as $width => $algorithm) {
    same($width, Legacy_Rijndael::blockSize($algorithm, $mode), 'static block size');
    same($width, mcrypt_get_block_size($algorithm, $mode), 'block size');
    same($width, mcrypt_get_iv_size($algorithm, $mode), 'IV size');
    $vector = mcrypt_create_iv($width);
    same($width, strlen($vector), 'random IV');
    foreach ([16, 24, 32] as $size) {
        $secret = str_repeat('K', $size);
        $data = str_repeat('x', $width) . "\0ok";
        $bytes = mcrypt_encrypt($algorithm, $secret, $data, $mode, $vector);
        same(str_pad($data, 2 * $width, "\0"), mcrypt_decrypt($algorithm, $secret, $bytes, $mode, $vector), 'CBC round trip');
    }
}
foreach ([0, 1, 15, 17, 23, 25, 31, 33] as $size) {
    $bad = str_repeat('x', $size);
    same(false, mcrypt_encrypt($cipher, $bad, $plain, $mode, $iv), 'invalid key');
    same(false, mcrypt_decrypt($cipher, $bad, $encrypted, $mode, $iv), 'invalid decrypt key');
}
same(false, mcrypt_encrypt($cipher, $key, $plain, $mode), 'missing IV');
same(false, mcrypt_encrypt($cipher, $key, $plain, $mode, 'short'), 'short IV');
same(false, mcrypt_decrypt($cipher, $key, 'short', $mode, $iv), 'invalid ciphertext length');
same(false, ini_set('sevenbridge.allow_ecb_encrypt', '1'), 'system-only setting');
$warnings = [];
set_error_handler(function ($level, $message) use (&$warnings) {
    $warnings[] = $message;
});
same(false, mcrypt_encrypt($cipher, $key, $plain, MCRYPT_MODE_ECB), 'ECB blocked');
restore_error_handler();
same(1, count($warnings), 'ECB warning');
foreach (['mcrypt_encrypt', 'mcrypt_decrypt'] as $name) {
    foreach ([$name, ['Legacy_Rijndael', $name]] as $callable) {
        foreach (['key', 'data'] as $arg) {
            $parameter = new ReflectionParameter($callable, $arg);
            same(1, count($parameter->getAttributes('SensitiveParameter')), 'sensitive parameters');
        }
    }
}
restore_error_handler();
printf("SevenBridge / %d extension checks passed\n", $checks - $shared);
