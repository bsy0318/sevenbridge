<?php
error_reporting(E_ALL & ~E_DEPRECATED);
$checks = 0;
function check_removed($want, $actual, $name)
{
    global $checks;
    if ($want !== $actual) {
        throw new RuntimeException($name . ' expected ' . var_export($want, true) . ' got ' . var_export($actual, true));
    }
    ++$checks;
}

if (PHP_VERSION_ID >= 80000) {
    check_removed(true, extension_loaded('sevenbridge'), 'extension');
    check_removed(false, create_function('$cb', 'return $cb();'), 'no arbitrary evaluation');
}
check_removed(22, ezmlm_hash('TEST'), 'case folding');
check_removed(10, ezmlm_hash('abc@EXAMPLE.com'), 'overflow');
check_removed(48, ezmlm_hash("xx\0xx"), 'binary input');
check_removed(28, ezmlm_hash(''), 'empty');
$all = implode('', array_map('chr', range(0, 255)));
$codes = str_split('kwamid');
$table = '';
foreach ($codes as $src) {
    foreach ($codes as $dst) {
        $table .= convert_cyr_string($all, strtoupper($src), $dst);
    }
}
check_removed('a2df499e0ced62ca8934cdaeb5722c389d68c738187207e284ddcc8940aaf562', hash('sha256', $table), 'all Cyrillic mappings');
if (PHP_VERSION_ID >= 80000 || function_exists('money_format')) {
    setlocale(LC_MONETARY, 'C');
    check_removed('-1234.56', money_format('%i', -1234.56), 'international money');
    check_removed('  -1234.56', money_format('%10.2n', -1234.56), 'width');
    check_removed('(1234.56)', money_format('%(n', -1234.56), 'parentheses');
    check_removed('75.0%', money_format('%.1n%%', 75), 'escape');
    check_removed(false, @money_format('%i%n', 7), 'one conversion');
    check_removed(false, @money_format('%s', 7), 'invalid conversion');
}
$fp = fopen('php://memory', 'w+');
fwrite($fp, "A<b>bc</b>\n<!-- comment\ncontinues -->ok\n<em>x</em>\n");
rewind($fp);
check_removed(false, @fgetss($fp, 0), 'bad length');
check_removed("Abc\n", fgetss($fp), 'line');
check_removed('', fgetss($fp), 'comment');
check_removed("ok\n", fgetss($fp), 'comment end');
check_removed("<em>x</em>\n", fgetss($fp, 80, '<em>'), 'allowed tags');
check_removed(false, fgetss($fp), 'eof');
if (extension_loaded('zlib')) {
    rewind($fp);
    check_removed("Abc\n", gzgetss($fp, 80), 'zlib stream');
}
rewind($fp);
$filter = stream_filter_append($fp, 'string.strip_tags', STREAM_FILTER_READ, '<em>');
check_removed(true, is_resource($filter), 'stream filter');
check_removed("Abc\nok\n<em>x</em>\n", stream_get_contents($fp), 'filtered stream');
fclose($fp);
$file = new SplTempFileObject();
$file->fwrite("<p>one</p>\n<b>two</b>\n");
$file->rewind();
check_removed("one\n", $file->fgetss(), 'SPL read');
check_removed("<b>two</b>\n", $file->fgetss('<b>'), 'SPL allowed');
check_removed(false, $file->fgetss(), 'SPL eof');
$a = SplFixedArray::fromArray([42, null]);
$b = new SplFixedArray(0);
check_removed(false, $b->valid(), 'empty fixed array');
check_removed(0, $a->key(), 'first position');
check_removed(42, $a->current(), 'first element');
$a->next();
check_removed(1, $a->key(), 'second position');
check_removed(true, $a->valid(), 'null is valid');
check_removed(null, $a->current(), 'second element');
$a->next();
check_removed(false, $a->valid(), 'end of fixed array');
$a->rewind();
check_removed(42, $a->current(), 'rewind');
unset($a, $b, $file);
for ($i = 0; $i < 200; $i++) {
    $a = new SplFixedArray(1);
    if ($a->key() !== 0) throw new RuntimeException('Leaked cursor');
    $a->next();
    unset($a);
}
class ExportCase {
    public $value = 1;
    const CODE = 7;
    public function calculate($count) { return $count; }
}
$objects = [
    'ReflectionFunction' => ['strlen'],
    'ReflectionClass' => ['ExportCase'],
    'ReflectionObject' => [new ExportCase()],
    'ReflectionMethod' => ['ExportCase', 'calculate'],
    'ReflectionProperty' => ['ExportCase', 'value'],
    'ReflectionParameter' => ['strlen', 0],
    'ReflectionExtension' => ['date'],
];
if (class_exists('ReflectionClassConstant')) $objects['ReflectionClassConstant'] = ['ExportCase', 'CODE'];
foreach ($objects as $class => $args) {
    $r = new $class(...$args);
    $args[] = true;
    check_removed((string)$r, $class::export(...$args), $class);
    check_removed((string)$r, Reflection::export($r, true), 'reflector');
}
ob_start();
$out = ReflectionFunction::export('strlen');
$printed = ob_get_clean();
check_removed(null, $out, 'print result');
check_removed((string)new ReflectionFunction('strlen') . "\n", $printed, 'print contents');
if (extension_loaded('filter')) {
    check_removed(521, FILTER_SANITIZE_MAGIC_QUOTES, 'legacy filter identifier');
    check_removed(521, filter_id('magic_quotes'), 'legacy filter lookup');
    check_removed(true, in_array('magic_quotes', filter_list(), true), 'legacy filter list');
    $spec = ['a' => 521, 'b' => ['filter' => 521]];
    check_removed(['a' => "a\\'b", 'b' => "b\\'c"], filter_var_array(['a' => "a'b", 'b' => "b'c"], $spec), 'filter array');
    check_removed(['a' => 521, 'b' => ['filter' => 521]], $spec, 'filter array unchanged');
    check_removed("a\\'b", filter_var("a'b", FILTER_SANITIZE_MAGIC_QUOTES), 'magic quotes');
    check_removed('https://example.org', filter_var('https://example.org', FILTER_VALIDATE_URL, FILTER_FLAG_SCHEME_REQUIRED | FILTER_FLAG_HOST_REQUIRED), 'URL');
}
if (extension_loaded('fileinfo') && (PHP_VERSION_ID >= 80000 || method_exists('finfo', 'finfo'))) {
    $info = new finfo();
    check_removed(null, $info->finfo(FILEINFO_MIME_TYPE), 'fileinfo constructor alias');
    check_removed('text/plain', $info->buffer('Hello world'), 'fileinfo type');
}
echo 'PHP ', PHP_VERSION, ' / ', $checks, " removed API checks passed\n";
