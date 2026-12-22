<?php
if (!extension_loaded('sevenbridge') || function_exists('each') || function_exists('utf8_encode')) {
    throw new RuntimeException('Disabled functions were restored');
}
foreach (['create_function', 'filter_var', 'xmlrpc_decode'] as $disabled) {
    if (in_array($disabled, explode(',', ini_get('disable_functions')), true) && function_exists($disabled)) {
        throw new RuntimeException($disabled . ' was restored');
    }
}
if (!function_exists('mb_ereg')) {
    function mb_ereg($pattern, $string, &$matches = null) {
        throw new RuntimeException('Unexpected user callback');
    }
}
if (mbereg('a', 'a', $matches) !== false) {
    throw new RuntimeException('Disabled target was accessible');
}
$key = str_repeat('K', 16);
if (function_exists('mcrypt_encrypt') ||
    Legacy_Rijndael::mcrypt_encrypt('rijndael-128', $key, 'data', 'cbc', str_repeat('x', 16)) !== false) {
    throw new RuntimeException('Disabled encryption was accessible');
}
$td = mcrypt_module_open('rijndael-128', '', 'cbc', '');
if (mcrypt_generic_init($td, $key, str_repeat('x', 16)) !== 0 || mcrypt_generic($td, 'data') !== false) {
    throw new RuntimeException('Module bypassed disabled encryption');
}
echo "disable_functions checks passed\n";
