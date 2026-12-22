<?php
function verify_optional($ok, $name)
{
    if (!$ok) throw new RuntimeException($name);
}
foreach (['gd', 'gmp', 'ldap'] as $module) verify_optional(extension_loaded($module), $module);
verify_optional(gmp_random(0) == 0, 'zero bits');
foreach ([-1, 1, 3] as $limbs) {
    $value = gmp_random($limbs);
    verify_optional($value >= 0 && $value < gmp_pow(2, abs($limbs) * PHP_INT_SIZE * 8), 'GMP range');
}
verify_optional(gmp_random(PHP_INT_MIN) === false, 'GMP size bound');
$conn = ldap_connect('ldap://127.0.0.1:389');
verify_optional(ldap_control_paged_result($conn, 20, true, "abc\0def"), 'set controls');
verify_optional(ldap_get_option($conn, LDAP_OPT_SERVER_CONTROLS, $controls), 'read controls');
verify_optional(isset($controls[LDAP_CONTROL_PAGEDRESULTS]), 'paging OID');
verify_optional(ldap_control_paged_result($conn, -1) === false, 'negative page');
$r = new ReflectionFunction('ldap_control_paged_result_response');
verify_optional($r->getParameters()[2]->isPassedByReference() && $r->getParameters()[3]->isPassedByReference(), 'LDAP output references');
$input = tempnam(sys_get_temp_dir(), 'sbi');
$output = tempnam(sys_get_temp_dir(), 'sbo');
try {
    $image = imagecreatetruecolor(8, 4);
    imagefilledrectangle($image, 4, 0, 7, 3, 0xffffff);
    verify_optional(image2wbmp($image, $output), 'image2wbmp');
    $data = file_get_contents($output);
    verify_optional(substr($data, 0, 4) === "\0\0\x08\x04" && ord($data[4]) === 15, 'WBMP pixels');
    foreach (['png','jpeg'] as $kind) {
        $save = 'image' . $kind;
        $convert = $kind . '2wbmp';
        verify_optional($save($image, $input), 'source');
        verify_optional($convert($input, $output, 4, 4, 4), $convert);
        verify_optional(substr(file_get_contents($output), 0, 4) === "\0\0\x04\x02", 'aspect ratio');
        verify_optional($convert($input, $output, 1, 1, 9) === false, 'threshold');
    }
} finally {
    unlink($input);
    unlink($output);
}
echo "GD, GMP and LDAP checks passed\n";
