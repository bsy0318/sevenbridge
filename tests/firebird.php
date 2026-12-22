<?php
if (PHP_SAPI !== 'cli' || !getenv('SB_FIREBIRD_TEST_DATABASE')) exit(2);
function expect_db($expected, $actual)
{
    if ($expected !== $actual) throw new RuntimeException(var_export($actual, true) . ' ' . ibase_errmsg());
}
$link = ibase_connect(getenv('SB_FIREBIRD_TEST_DATABASE'), getenv('ISC_USER'), getenv('ISC_PASSWORD'), 'UTF8');
expect_db(true, is_resource($link));
$table = 'SB_' . bin2hex(random_bytes(5));
expect_db(true, ibase_query($link, "CREATE TABLE $table (ID INTEGER PRIMARY KEY, LABEL VARCHAR(20))"));
try {
    $tx = ibase_trans($link);
    expect_db(true, is_resource($tx));
    $query = ibase_prepare($tx, "INSERT INTO $table VALUES (?, ?)");
    expect_db(true, is_resource($query));
    expect_db(true, ibase_execute($query, 1, 'first'));
    expect_db(1, ibase_affected_rows($tx));
    expect_db(true, ibase_free_query($query));
    expect_db(true, ibase_commit($tx));
    $tx = ibase_trans();
    expect_db(true, ibase_query($tx, "DELETE FROM $table"));
    expect_db(true, ibase_rollback($tx));
    $result = ibase_query("SELECT * FROM $table WHERE ID = ?", 1);
    expect_db(2, ibase_num_fields($result));
    expect_db('ID', ibase_field_info($result, 0)['name']);
    expect_db(['ID' => 1, 'LABEL' => 'first'], ibase_fetch_assoc($result));
    expect_db(false, ibase_fetch_row($result));
    expect_db(true, ibase_free_result($result));
    expect_db(false, ibase_fetch_row($result));
    expect_db('first', ibase_fetch_object(ibase_query($link, "SELECT * FROM $table"))->LABEL);
    expect_db([1, 'first'], ibase_fetch_row(ibase_query($link, "SELECT * FROM $table")));
    expect_db(false, ibase_query($link, "SELECT MISSING_COLUMN FROM $table"));
    expect_db(true, is_string(ibase_errmsg()) && ibase_errcode() !== false);
} finally {
    ibase_query($link, "DROP TABLE $table");
    ibase_close($link);
}
echo "Firebird checks passed\n";
