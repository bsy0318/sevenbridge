<?php
declare(strict_types=1);

require __DIR__ . '/vendor/autoload.php';
require __DIR__ . '/Converter.php';

$converter = new SevenBridge\Converter();
$source = <<<'INPUT'
<?php
class Cart {
    public $qty;
    public function Cart($qty) { $this->qty = $qty; }
}
function __autoload($name) { return; }
$text = 'abc';
$calc = create_function('$n', 'return $n * 2;');
$index = 1;
$value = (unset) $index++;
return [
    $text{1}, (real)'1.5', $calc(21), $index, $value, (new Cart(3))->qty,
    implode([1, 2], ':'), strpos('abc', 98), count(null), true ? 0 : 1 ? 2 : 3,
    is_int(mktime()), is_int(gmmktime()), mb_strrpos('abc', 'c', 'UTF-8')
];
INPUT;
$output = $converter->convert($source);
if (count($converter->changes) !== 13) throw new RuntimeException(implode(', ', $converter->changes));
$file = tempnam(sys_get_temp_dir(), 'sevenbridge');
try {
    file_put_contents($file, $output);
    $actual = require $file;
    if ($actual !== ['b', 1.5, 42, 2, null, 3, '1:2', 1, 0, 3, true, true, 2]) {
        throw new RuntimeException(var_export($actual, true));
    }
} finally {
    unlink($file);
}
$source = '<?php echo "create_function is a string"; $obj->implode([], ":");';
if ($converter->convert($source) !== $source) throw new RuntimeException('Unrelated code changed');
foreach (['$body', '"return system(123);"', '"return 1; }; echo 42; {"'] as $argument) {
    try {
        $converter->convert('<?php $fn = create_function("", ' . $argument . ');');
    } catch (RuntimeException $e) {
        if (str_contains($e->getMessage(), 'manual conversion')) continue;
        throw $e;
    }
    throw new RuntimeException('Unverified callback accepted');
}
$converter->convert('<?php parse_str($query); ldap_sort($conn, $result, "cn");');
if (count($converter->review) !== 2) throw new RuntimeException('Missing review items');
echo "Migration checks passed\n";
