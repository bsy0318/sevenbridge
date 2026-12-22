<h1 align="center">
  <img src="docs/sevenbridge.svg" width="100%" alt="SevenBridge — PHP 7 compatibility extension">
</h1>

<p align="center"><strong>English</strong> &nbsp;·&nbsp; <a href="README.ko.md">한국어</a></p>

<p align="center">
  <img src="docs/badges.svg" alt="Version 1.2.0 · PHP 8.5 and 8.6 · CMake 3.25 or later · Windows and Linux">
</p>

<p align="center">
  <a href="https://github.com/bsy0318/sevenbridge/releases">Download</a> &nbsp;·&nbsp;
  <a href="#installation">Installation</a> &nbsp;·&nbsp;
  <a href="#supported-features">Supported features</a> &nbsp;·&nbsp;
  <a href="#test-results">Test results</a> &nbsp;·&nbsp;
  <a href="#security">Security</a> &nbsp;·&nbsp;
  <a href="#building-from-source">Building from source</a> &nbsp;·&nbsp;
  <a href="#license">License</a>
</p>

**SevenBridge** is an extension for PHP 8.5 and 8.6 that lets you call functions and methods from PHP 7.0–7.4 by their original names.

Once you load the extension, code that uses `each()` runs unchanged.
You don’t need to install a Composer package or include any extra PHP files.

```php
$rows = ['Seoul' => 3, 'Busan' => 2];

while (list($city, $count) = each($rows)) {
    printf("%s → %d\n", $city, $count);
}
```

This guide describes the behavior of **SevenBridge 1.2.0** as implemented in the source code.
Earlier releases may support a different set of features.

## Installation

### 1. Check your PHP environment

Run these commands to check the PHP CLI version, build settings, configuration files, and extension directory.

```sh
php --ini
php -r 'printf("%s-%d-%s\n", PHP_VERSION, PHP_INT_SIZE * 8, PHP_ZTS ? "ts" : "nts");'
php -r 'echo ini_get("extension_dir"), PHP_EOL;'
```

The CLI and your web server may use different `php.ini` files.
For a web application, check which file the server reads before you edit it.

### 2. Download and enable the extension

Choose a package from [GitHub Releases](https://github.com/bsy0318/sevenbridge/releases) that matches your operating system, PHP version, CPU architecture, and thread safety setting.
**TS** stands for Thread Safe and **NTS** for Non-Thread Safe.

1. Compare the checksum of the downloaded file with the corresponding entry in `SHA256SUMS`.
2. If the checksums match, extract the archive and copy the module listed below to `extension_dir`. Keep the filename as shown.
3. Add the line for your platform to `php.ini`. Skip this step if you’ve already enabled the extension in `conf.d`.

| Platform | Module | `php.ini` entry |
| --- | --- | --- |
| Windows x64 | `php_sevenbridge.dll` | `extension=php_sevenbridge.dll` |
| Linux x86-64 | `sevenbridge.so` | `extension=sevenbridge.so` |

The Linux package was built on Debian Trixie with glibc.
The ZIP archive includes the module, a sample `conf.d/30-sevenbridge.ini` file, tests, and license documents.

### 3. Verify the installation

Restart PHP-FPM or your web server if you use either.
From the command line, check the extension details and run a small `mbereg()` test.

```sh
php --ri sevenbridge
php -r 'var_dump(mbereg("ab", "cab", $matches), $matches);'
```

The second command should print `int(2)` followed by an array containing `"ab"`.

### Choose a PHP 7 version

When behavior varies across PHP 7 minor releases, SevenBridge follows **PHP 7.0** by default.

To select a version, set `sevenbridge.php7_version` in `php.ini` to `7.0`, `7.1`, `7.2`, `7.3`, or `7.4`.
For example, `sevenbridge.php7_version=7.4` lets you call `array_merge()` without arguments.

PHP reads this setting at startup and applies it to the entire process.

## Supported features

| Area | Supported APIs and behavior |
| --- | --- |
| Arrays, files, and SPL | `each()`, `fgetss()`, `gzgetss()`, `string.strip_tags`, `SplFileObject::fgetss()` and the `fgetss()` method inherited by subclasses, iterator methods on `SplFixedArray` |
| Strings and dates | `convert_cyr_string()`, `ezmlm_hash()`, `hebrevc()`, `money_format()`, `utf8_encode()`, `utf8_decode()`, `strftime()`, `gmstrftime()` |
| Regular expressions | `ereg*`, `split()`, `spliti()`, `mbereg*`, `mbsplit()` |
| Multibyte strings | `mb_strlen()`, `mb_substr()`, `mb_strpos()`, `mb_strrpos()`, `mb_substr_count()`, `mb_convert_encoding()`, `mb_check_encoding()`, `mb_internal_encoding()`, `mb_chr()`, `mb_ord()`, `mb_str_split()` |
| Reflection and DOM | Static `export()` methods, `ReflectionType::isBuiltin()`, 11 legacy DOM classes and their inherited methods |
| Callbacks and constructors | `create_function()` (limited support), `__autoload()`, constructors named after their class, and some static calls |
| Arguments | Reversed arguments to `implode()`, integer literals as search needles in string functions, `mktime()` without arguments |
| Filters and aliases | `FILTER_SANITIZE_MAGIC_QUOTES`, `filter_id('magic_quotes')`, `is_real()`, `restore_include_path()`, `get_magic_quotes_*()`, the ZIP alias `OPSYS_Z_CPM` |
| Data conversion | WDDX packets, XML-RPC requests and server callbacks, `recode_string()`, `recode_file()` |
| Mail and spell checking | MIME headers, modified UTF-7 for mailbox names, Base64, quoted-printable, PSpell personal dictionaries and suggestions |
| Legacy encryption | `Legacy_Rijndael`, `mcrypt_encrypt()`, `mcrypt_decrypt()`, and the module functions<br>Rijndael-128, Rijndael-192, and Rijndael-256 in CBC and ECB modes |

SevenBridge uses PHP’s native mbstring functions when available.
If you have iconv but no mbstring, you can still use the multibyte string functions listed above.

Reflection and DOM methods that raised a warning and returned `null` in PHP 7 do the same in SevenBridge.

<details>
<summary><strong>Extension requirements and limitations</strong></summary>

### Strings, regular expressions, and spell checking

- The iconv implementation supports a limited set of encodings, including UTF-8, UTF-16BE/LE, EUC-KR, and CP949.
  Install mbstring for other mbstring functions or more accurate encoding detection.
- Without mbregex, SevenBridge uses PCRE2 to search UTF-8 strings.
  Matches may differ from those returned by Oniguruma.
- On Windows, `money_format()` supports a subset of the C locale’s formats.
- Spell-check results and suggestions depend on the installed dictionaries and Enchant.

### Extensions and drivers

- SevenBridge uses DOM to decode XML.
- Load GD, GMP, Fileinfo, EXIF, zlib, ZIP, or LDAP to use the corresponding extension’s legacy APIs.
- LDAP sorting applies when you fetch results with `ldap_get_entries()` or iterate through entries in order, starting with the first.
- OCI debug output shows only OCI8 function names and omits argument values.
- With PDO Firebird, you can use a subset of the `ibase_*` functions to connect to a database, prepare and execute queries, fetch results, manage transactions, and handle errors.<br>
  Each connection supports one active transaction at a time.
  BLOB handling, event subscriptions, and service management are unsupported.
- Remote IMAP connections, OCI8, and PDO_OCI each require the corresponding driver.
  The package doesn’t include database clients or mail servers.

The PHP migration guides list the extensions removed from [PHP 7.4](https://www.php.net/manual/en/migration74.removed-extensions.php) and [PHP 8.4](https://www.php.net/manual/en/migration84.removed-extensions.php).

### How SevenBridge handles calls at compile time

SevenBridge adjusts some direct calls at compile time to match PHP 7 behavior.
It can’t process syntax that the PHP parser rejects.

If a file contains a namespace declaration, a `use function` statement, or a group `use` declaration, SevenBridge adjusts only calls that explicitly name a global function, such as `\substr()`.

In other files, SevenBridge can treat a method as static when all three conditions hold.

- The class has no parent class and implements no interfaces.
- The method is `public` and its body doesn’t use `$this`.
- The static call appears in the file that declares the method.

### Arguments and version-specific behavior

You can call `parse_str()` or `mb_parse_str()` with a single argument only when the query string is a literal in the source code.
In this form, neither function overwrites existing variables or reserved names.

If the query string comes from a variable, pass a second variable to receive the result.

| API | Behavior by PHP 7 compatibility setting |
| --- | --- |
| `Reflector` interface | 7.0–7.3 require a static `export()` method. A PHP 8 class that implements `Reflector` directly may fail to load if it omits this method.<br>In 7.4, the method is optional. |
| `ArrayIterator` constructor | 7.0 and 7.1 accept an iterator class name as the third argument.<br>Passing that argument in 7.2–7.4 throws an exception. |
| Failed `mbereg()` match | 7.0 leaves the existing capture array intact. Versions 7.1–7.4 clear it. |

SevenBridge does not suppress [PHP 8.6 deprecation notices](https://www.php.net/manual/en/migration86.deprecated.php).

</details>

## Test results

### Behavior compared with PHP 7

The [parity test](tests/parity.php) runs 840 shared cases and compares the results with [recorded results for each PHP 7 version](tests/php7.json).

For the direct comparison, we ran PHP 8.6.1 NTS on Linux with SevenBridge, native mbstring, PDO SQLite, cURL, and Fileinfo.
We compared the results against all five PHP 7 minor releases, from 7.0 through 7.4.

PHP 8.6.1 matched PHP 7 exactly in **3,906 of 4,247 cases**, including deprecation notices.
In the remaining **341 cases**, only the deprecation notices (`E_DEPRECATED`) differed.

Return values, types, output, other warnings, exceptions, and recorded state changes matched in every case.
These results apply only to the inputs and environments tested.

### API coverage by version

The [API comparison report](docs/php70-to-86.json) compares the APIs present in each PHP 7 image with those in PHP 8.6.1 NTS on Linux.
For each comparison, we loaded the required extensions on PHP 8.6.1, including FTP with TLS support, mbstring, and mbregex.

Function counts cover only built-in functions. Public method counts include inherited methods.
The constants column combines global and class constants.

| PHP baseline | Functions | Public methods | Classes, interfaces, and traits | Constants | Missing names |
| --- | ---: | ---: | ---: | ---: | ---: |
| 7.0.33 | 1,077 | 2,279 | 151 | 1,711 | 0 |
| 7.1.33 | 1,086 | 2,309 | 154 | 1,725 | 0 |
| 7.2.34 | 1,182 | 2,325 | 156 | 1,862 | 0 |
| 7.3.33 | 1,190 | 2,346 | 158 | 1,966 | 0 |
| 7.4.33 | 1,194 | 2,386 | 160 | 1,978 | 0 |

All API names from the five PHP 7 images were present.
The report tracks differences in argument metadata, declaring classes, and constant values separately from missing names.

Compared with PHP 7.0.33, we found the following differences.

- **91 functions and 67 methods** differed in the number of required arguments, the total number of arguments, or whether they accepted a variable number of arguments.
- **66 methods** had a different declaring class.
- **206 constants** had different values, including constants that identify the version or platform.
  Of those, 134 were [token numbers assigned by the PHP parser](https://www.php.net/manual/en/tokens.php).

### Argument and constant tests

The [argument tests](tests/arguments.php) check return values and warning messages.
In total, 68 tests passed on PHP 7.0.33 and 70 on PHP 8.6.1.
The two additional tests on PHP 8.6.1 check that the extension leaves existing variables intact.

The [constant tests](tests/constants.php) check token names, Reflection access controls and method attributes, iterator flags, file matching, and PDO fetch modes against the current PHP engine.

### Local tests

We ran the CMake tests on both TS and NTS builds of PHP 8.5.13 on Windows and PHP 8.5.14 and 8.6.1 on Linux.

- On Linux, we ran the same [104 behavior checks](tests/surface.php) on PHP 7.0.33 and on PHP 8.6.1 with SevenBridge.
- The [standalone tests](tests/standalone.php) verified the extension’s built-in functionality.
- The [Firebird tests](tests/firebird.php) used a dedicated database to check query execution and transaction handling.

### Release checks

The release workflow saves comparison results in `php7-behavior-report`.
It blocks publication if any parity test fails or if any API or test is missing.

New differences in argument metadata, declaring classes, constant values, or warnings also block publication.

With `--strict`, the [comparison tool](tools/compare.py) counts even known differences as failures.
The current build reports `strict_match: false`.

## Security

### Function creation and serialization

[`create_function()`](https://www.php.net/manual/en/function.create-function.php) never executes the supplied string as PHP code.
The function body must contain a single return expression.
That expression may use only simple parameters, literals, basic arithmetic, comparisons, and string concatenation.

For a supported expression, `create_function()` returns a callable string.
If the body contains a function call or another unsupported construct, it returns `false`.

SevenBridge preserves the serialization restrictions on `PDO`, `PDOStatement`, `Generator`, and `CURLFile`.
Restoring legacy constant names doesn’t re-enable obsolete OpenSSL padding or allow `assert` to execute strings as code.

### XML processing

The XML decoder rejects packets that contain a DTD or exceed 4 MiB.
WDDX doesn’t instantiate arbitrary classes.
XML-RPC handles only calls to registered methods and permitted introspection requests.

### Legacy encryption

CBC and ECB alone can’t detect tampering.
Use authenticated encryption for new data.

- Keys must be 16, 24, or 32 bytes long.
- For CBC, the initialization vector must be the same length as the block size.
- ECB encryption is disabled by default. To enable it, set `sevenbridge.allow_ecb_encrypt=1` in PHP’s startup configuration.

## Building from source

You’ll need CMake 3.25 or later and the development headers for your target PHP version.
The build workflow compiles the extension, runs CTest, and writes the ZIP archive and SHA-256 checksums to `dist/`.

<details>
<summary><strong>Build commands for Windows, Linux, and Docker</strong></summary>

### Windows

Open an x64 MSVC Developer PowerShell session with NMake available.

```powershell
$env:PHP_DIR = 'C:\php'
$env:PHP_SDK_DIR = 'C:\php-devel'
cmake --workflow --preset windows
```

[build.ps1](build.ps1) supports `-Help`, `-Docker`, and `-All`.
To run the MSVC build script directly, use `.\build-windows.ps1 -PhpDir C:\php -DevelDir C:\php-devel`.

### Linux

Install a C11 compiler and Make.
Make sure the `php-config` on your `PATH` matches the target PHP version.

```sh
cmake --workflow --preset linux
```

To build without CMake, run `phpize`, `./configure --enable-sevenbridge`, and `make -j2` in that order.

### Docker

The first command builds the package and saves it to `./dist`.
The next two commands build the CLI image and display the extension details.

```sh
docker build --target package --output type=local,dest=./dist .
docker build -t sevenbridge:local .
docker run --rm sevenbridge:local php --ri sevenbridge
```

</details>

### Releases

The [release workflow](.github/workflows/release.yml) produces eight builds across Windows and Linux.
Before publishing, it compares the API on Linux PHP 8.6 NTS with the APIs in all five PHP 7 reference images and checks the package contents.

- A manual run on `main` builds and tests the packages without publishing them.
- Pushing a release tag that matches the source version, such as `v1.2.0`, publishes the binaries, ZIP archives, and checksums.

## License

[PolyForm Noncommercial 1.0.0](LICENSE) applies to noncommercial use.<br>
For commercial use, contact [webesnw@gmail.com](mailto:webesnw@gmail.com).
