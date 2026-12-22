<?php
$passed = 0;
function verify_bridge($expected, $actual, $label)
{
    global $passed;
    if ($actual !== $expected) throw new RuntimeException($label . ' returned ' . var_export($actual, true));
    ++$passed;
}

if (defined('ZipArchive::OPSYS_CPM')) verify_bridge(ZipArchive::OPSYS_CPM, ZipArchive::OPSYS_Z_CPM, 'ZIP CP/M alias');
foreach (['return phpinfo();', 'return $x();', 'return $$x;', 'return $x; echo 1;',
    'return $x->value;', 'return "$x";', 'return (1;', 'return $missing;', 'return 1 + ;',
    'return $x . "\n";', 'return "a"();', 'return ' . str_repeat('1+', 128) . '1;'] as $body) {
    verify_bridge(false, create_function('$x', $body), 'reject unsupported body');
}
verify_bridge(false, create_function('$x, $x', 'return $x;'), 'duplicate arguments');
verify_bridge(false, create_function('$a = phpinfo()', 'return $a;'), 'unsupported defaults');
$fn = create_function('$x', 'return -($x + 3) * 2 == -12;');
verify_bridge(true, $fn(3), 'expression');
verify_bridge(false, $fn(1), 'expression');
verify_bridge('나 & é', recode_string('HTML..UTF-8', '나 &amp; &eacute;'), 'entities');
verify_bridge('café', recode('l1..utf8', "caf\xe9"), 'Latin-1');
verify_bridge(false, recode_string('bogus..utf8', '12'), 'bad encoding');
$in = fopen('php://memory', 'w+');
$out = fopen('php://memory', 'w+');
fwrite($in, "caf\xe9");
rewind($in);
verify_bridge(true, recode_file('latin1..utf8', $in, $out), 'recode stream');
rewind($out);
verify_bridge('café', stream_get_contents($out), 'recode output');
fclose($in);
fclose($out);
verify_bridge("abc\0", imap_base64(imap_binary("abc\0")), 'base64');
verify_bridge('a=b', imap_qprint(imap_8bit('a=b')), 'quoted printable');
verify_bridge('한글', imap_utf8('=?UTF-8?B?7ZWc6riA?='), 'MIME');
if (extension_loaded('mbstring') || extension_loaded('iconv')) {
    verify_bridge(true, mb_internal_encoding('UTF-8'), 'mb encoding');
    verify_bridge(2, mb_strlen('한글'), 'mb length');
    verify_bridge('글', mb_substr('한글', -1), 'mb substring');
    verify_bridge(1, mb_strpos('한글', '글'), 'mb offset');
    verify_bridge(2, mb_strrpos('한글한', '한', 1), 'mb reverse offset');
    verify_bridge(2, mb_substr_count('한글한', '한'), 'mb occurrences');
    verify_bridge("한글", mb_convert_encoding(mb_convert_encoding("한글", "UTF-16BE"), "UTF-8", "UTF-16BE"), 'mb round trip');
    verify_bridge(false, mb_check_encoding("\xff", 'UTF-8'), 'mb invalid UTF-8');
    verify_bridge('한', mb_chr(mb_ord('한글')), 'mb codepoint');
    verify_bridge(['한글', '테스', '트'], mb_str_split('한글테스트', 2), 'mb split');
}
verify_bridge('A&-B', imap_utf8_to_mutf7('A&B'), 'ampersand');
if (function_exists('iconv') || function_exists('mb_convert_encoding')) {
    verify_bridge('한글 & café', imap_mutf7_to_utf8(imap_utf8_to_mutf7('한글 & café')), 'mailbox name');
}
if (class_exists('DOMDocument')) {
    $a = ['id' => 7, 'tags' => ['A & B', '<확인>', false, 4.25, null]];
    $b = "test";
    verify_bridge($a, wddx_deserialize(wddx_serialize_value($a)), 'WDDX value');
    verify_bridge(compact('a', 'b'), wddx_deserialize(wddx_serialize_vars(['a', 'b'])), 'WDDX variables');
    $p = wddx_packet_start('test');
    verify_bridge(true, is_resource($p), 'WDDX packet');
    verify_bridge(true, wddx_add_vars($p, 'b'), 'WDDX add');
    verify_bridge(['b' => 'test'], wddx_deserialize(wddx_packet_end($p)), 'WDDX packet end');
    verify_bridge(false, wddx_packet_end($p), 'closed packet');
    verify_bridge($a, xmlrpc_decode(xmlrpc_encode($a)), 'XML-RPC value');
    $payload = "x\0y";
    verify_bridge(true, xmlrpc_set_type($payload, 'base64'), 'XML-RPC binary');
    verify_bridge('base64', xmlrpc_get_type($payload), 'XML-RPC tag');
    verify_bridge("x\0y", xmlrpc_decode(xmlrpc_encode($payload))->scalar, 'XML-RPC base64');
    $req = xmlrpc_encode_request('sum', [3, 4]);
    verify_bridge([3, 4], xmlrpc_decode_request($req, $name), 'XML-RPC request');
    verify_bridge('sum', $name, 'XML-RPC method');
    $server = xmlrpc_server_create();
    verify_bridge(true, is_resource($server), 'server handle');
    verify_bridge(true, xmlrpc_server_register_method($server, 'sum', function ($name, $params, $extra) {
        return array_sum($params) + $extra;
    }), 'registered');
    verify_bridge(9, xmlrpc_decode(xmlrpc_server_call_method($server, $req, 2)), 'server result');
    $unknown = xmlrpc_encode_request('phpinfo', []);
    verify_bridge(true, xmlrpc_is_fault(xmlrpc_decode(xmlrpc_server_call_method($server, $unknown, null))), 'unregistered');
    verify_bridge(true, xmlrpc_server_destroy($server), 'destroy');
    verify_bridge(false, xmlrpc_server_call_method($server, $req, 2), 'closed server');
    foreach (['<!DOCTYPE x [<!ENTITY x "test">]><value>&x;</value>', "<value>\0</value>", '<value>'] as $invalid) {
        verify_bridge(null, xmlrpc_decode($invalid), 'invalid XML');
        verify_bridge(null, wddx_deserialize($invalid), 'invalid WDDX');
    }
}
$path = tempnam(sys_get_temp_dir(), 'sb-');
try {
    $dict = pspell_new_personal($path, 'zz');
    verify_bridge(true, is_int($dict), 'personal dictionary');
    verify_bridge(true, pspell_add_to_session($dict, 'temporary'), 'session add');
    verify_bridge(true, pspell_check($dict, 'temporary'), 'session lookup');
    pspell_clear_session($dict);
    verify_bridge(false, pspell_check($dict, 'temporary'), 'session clear');
    verify_bridge(true, pspell_add_to_personal($dict, 'sevenbridge'), 'personal add');
    verify_bridge(true, pspell_save_wordlist($dict), 'personal save');
    $loaded = pspell_new_personal($path, 'zz');
    verify_bridge(true, pspell_check($loaded, 'sevenbridge'), 'lookup after reload');
    file_put_contents($path, "unrelated\n");
    verify_bridge(false, pspell_check(pspell_new_personal($path, 'zz'), 'unrelated'), 'invalid dictionary');
    verify_bridge(false, pspell_save_wordlist($loaded), 'preserve unrelated file');
    verify_bridge("unrelated\n", file_get_contents($path), 'unrelated contents');
} finally {
    unlink($path);
}
verify_bridge(null, oci_internal_debug(true), 'enable trace');
verify_bridge(null, ociinternaldebug(false), 'disable trace');
echo "$passed standalone checks passed\n";
