<?php
$key = hex2bin('2b7e151628aed2a6abf7158809cf4f3c');
$plain = hex2bin('6bc1bee22e409f96e93d7e117393172a');
$encrypted = hex2bin('3ad77bb40d7a3660a89ecaf32466ef97');
if (mcrypt_encrypt(MCRYPT_RIJNDAEL_128, $key, $plain, MCRYPT_MODE_ECB) !== $encrypted) {
    throw new RuntimeException('Explicit ECB compatibility failed');
}
echo "ECB compatibility check passed\n";
