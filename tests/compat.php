<?php
$checks = 0;
function same($expected, $actual, $case)
{
    global $checks;
    if ($expected !== $actual) {
        throw new RuntimeException($case . ' expected ' . var_export($expected, true)
            . ', got ' . var_export($actual, true));
    }
    ++$checks;
}

if (PHP_VERSION_ID >= 80000) {
    same(true, extension_loaded('sevenbridge'), 'extension');
}
date_default_timezone_set('UTC');
set_error_handler(function ($level, $message) {
    if ($level === E_DEPRECATED) return true;
    throw new ErrorException($message, 0, $level);
});

$rows = ['a' => 7, 3 => false, 'z' => null];
$copy = $rows;
same([1 => 7, 'value' => 7, 0 => 'a', 'key' => 'a'], each($rows), 'each order');
same('a', key($copy), 'separate array pointer');
same(3, key($rows), 'pointer advanced');
same([1 => false, 'value' => false, 0 => 3, 'key' => 3], each($rows), 'false value');
same(null, each($rows)['value'], 'null value');
same(false, each($rows), 'end');
reset($rows);
$keys = [];
while (list($key, $value) = each($rows)) $keys[] = $key;
same(['a', 3, 'z'], $keys, 'each key order');
$empty = [];
while (list($key, $value) = each($empty)) throw new RuntimeException('unexpected entry');
same(false, each($empty), 'empty array');
same(true, is_real(1.5), 'float');
same(false, is_real('1.5'), 'numeric string');
same(false, get_magic_quotes_gpc(), 'magic quotes');
same(false, get_magic_quotes_runtime(), 'runtime quotes');
same("abc<br />\ndef", hebrevc("abc\ndef"), 'hebrevc');
$path = get_include_path();
set_include_path(__DIR__);
same(null, restore_include_path(), 'restore_include_path result');
same($path, get_include_path(), 'restored path');

same(true, mbregex_encoding('UTF-8'), 'mbregex encoding');
same('UTF-8', mbregex_encoding(), 'get encoding');
same(1, mbereg('abc', 'abc'), 'match without registers');
same(6, mbereg('(한)(글)', '!한글', $regs), 'UTF-8 byte count');
same(['한글', '한', '글'], $regs, 'captures');
same(2, mberegi('ab', 'cAB', $regs), 'case insensitive match');
same(['AB'], $regs, 'case preserved');
same(1, mbereg('(a)?(b)', 'b', $regs), 'optional capture');
same(['b', false, 'b'], $regs, 'missing capture');
$regs = ['previous'];
same(false, mbereg('xyz', 'abc', $regs), 'miss');
same(PHP_VERSION_ID < 70100 || ini_get('sevenbridge.php7_version') === '7.0' ? ['previous'] : [], $regs, 'registers on miss');
same('abc+abc+', mbereg_replace('(abc)', '\\1+', 'abcabc'), 'mbereg_replace');
same('OK', mberegi_replace('xyz', 'OK', 'XYZ'), 'mberegi_replace');
same(['a', 'b,c'], mbsplit(',', 'a,b,c', 2), 'mbsplit');
same(true, mbereg_match('xy', 'xyz'), 'mbereg_match');
same(true, mbereg_search_init('ab09cd83', '[0-9]+'), 'search init');
same(true, mbereg_search(), 'search');
same(['09'], mbereg_search_getregs(), 'search registers');
same(['83'], mbereg_search_regs(), 'next registers');
same(8, mbereg_search_getpos(), 'search position');
same(true, mbereg_search_setpos(0), 'reset search');
same([2, 2], mbereg_search_pos(), 'search offsets');
same(false, mbereg_match('bc', 'abc'), 'anchored match');
same(true, mbereg_match('A', 'abc', 'i'), 'option');
same('abc[42]', mb_ereg_replace_callback('[0-9]+', function ($m) {
    return '[' . $m[0] . ']';
}, 'abc42'), 'replacement callback');
same(true, mb_ereg_search_init('가12나34', '[0-9]+'), 'Unicode search');
same([3, 2], mb_ereg_search_pos(), 'byte offsets');
same(5, mb_ereg_search_getpos(), 'byte position');
same(['34'], mb_ereg_search_regs(), 'second match');
same(false, mb_ereg_search(), 'end of search');
same(10, mb_ereg_search_getpos(), 'final byte position');
same(false, mb_ereg_search_getregs(), 'end of registers');

same("A\0\xc3\xa9", utf8_encode("A\0\xe9"), 'UTF-8 encoding');
same("A\0\xe9?", utf8_decode("A\0é한"), 'Latin-1 decoding');
same('1970-01-01 00:00:00', gmstrftime('%Y-%m-%d %H:%M:%S', 0), 'UTC');
same('2000-02-29', strftime('%Y-%m-%d', 951782400), 'leap day');
same(0, gmmktime(0, 0, 0, 1, 1, 70), 'epoch');
restore_error_handler();
printf("PHP %s / %d compatibility checks passed\n", PHP_VERSION, $checks);
