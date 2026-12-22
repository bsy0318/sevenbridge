<?php
if (PHP_SAPI !== 'cli' || $argc !== 2) exit(1);
$code = file_get_contents(__DIR__ . '/runtime.php');
if ($code === false || !str_starts_with($code, '<?php')) exit(1);
token_get_all($code, TOKEN_PARSE);
$data = "static const unsigned char sb_runtime[] = {\n";
foreach (str_split(substr($code, 5), 32) as $line) {
    $data .= implode(',', unpack('C*', $line)) . ",\n";
}
$data .= "0};\n";
if (file_put_contents($argv[1], $data) !== strlen($data)) exit(1);
