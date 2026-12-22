<?php
declare(strict_types=1);

require __DIR__ . '/vendor/autoload.php';
require __DIR__ . '/Converter.php';

if ($argc !== 3 || str_contains($argv[1], '://') || str_contains($argv[2], '://') || !is_file($argv[1])) {
    fwrite(STDERR, "Usage: php upgrade.php input.php output.php\n");
    exit(2);
}
try {
    $source = file_get_contents($argv[1]);
    if ($source === false) throw new RuntimeException('Could not read the input file');
    $converter = new SevenBridge\Converter();
    $output = $converter->convert($source);
    foreach ($converter->changes as $item) fwrite(STDERR, "Changed line $item\n");
    foreach ($converter->review as $item) fwrite(STDERR, "Review line $item\n");
    $stream = @fopen($argv[2], 'xb');
    if ($stream === false) throw new RuntimeException('Choose a new, writable output path');
    if (fwrite($stream, $output) !== strlen($output) || !fclose($stream)) throw new RuntimeException('Incomplete output');
    exit($converter->review ? 3 : 0);
} catch (Throwable $e) {
    fwrite(STDERR, $e->getMessage() . "\n");
    exit(1);
}
