<h1 align="center">
  <img src="docs/sevenbridge.svg" width="100%" alt="SevenBridge — Selected PHP 7 APIs for modern PHP">
</h1>

<p align="center">
  <strong>English</strong> &nbsp;·&nbsp; <a href="README_KR.md">한국어</a>
</p>

<p align="center">
  <img src="docs/badges.svg" alt="Version 1.1.0 · Tested on PHP 8.5 and 8.6 · CMake 3.25+ · Windows and Linux">
</p>

<p align="center">
  <a href="https://github.com/bsy0318/sevenbridge/releases">Downloads</a> &nbsp;·&nbsp;
  <a href="#quick-start">Quick start</a> &nbsp;·&nbsp;
  <a href="#install">Install</a> &nbsp;·&nbsp;
  <a href="#build">Build</a> &nbsp;·&nbsp;
  <a href="#api-coverage">API coverage</a> &nbsp;·&nbsp;
  <a href="#security">Security</a> &nbsp;·&nbsp;
  <a href="#test-matrix">Test matrix</a> &nbsp;·&nbsp;
  <a href="#license">License</a>
</p>

**SevenBridge** is a native PHP extension that provides selected PHP 7.0–7.4 functions and methods on newer PHP versions. Once the extension is loaded, applications can continue to call `each()`, `mbereg()`, and `Legacy_Rijndael::blockSize()` without including a separate PHP bootstrap file.

```php
$rows = ['Seoul' => 3, 'Busan' => 2];

while (list($city, $count) = each($rows)) {
    printf("%s → %d\n", $city, $count);
}
```


## Quick start

Run the following commands from the repository root to build and test SevenBridge in a PHP 8.6 CLI container. Docker is required.

```sh
docker build -t sevenbridge:local .
docker run --rm sevenbridge:local php --ri sevenbridge
docker run --rm sevenbridge:local php -r 'var_dump(mbereg("ab", "cab", $matches), $matches);'
```

The last command prints `int(2)` and an array containing `"ab"`. When the third argument is supplied, `mbereg()` returns the byte length of the matched string on success. If the third argument is omitted, the function returns `1` on success.

See [Build](#build) for instructions on creating an installation package. If a compatible extension binary is available, proceed to [Install](#install).

## Install

### 1. Identify the target PHP build

Use the PHP executable associated with the application to check the PHP version, integer size, thread safety, extension directory, and configuration files. The CLI and web server may use different PHP installations and INI files.

```sh
php -r 'printf("%s-%d-%s\n", PHP_VERSION, PHP_INT_SIZE * 8, PHP_ZTS ? "ts" : "nts");'
php -r 'echo ini_get("extension_dir"), PHP_EOL;'
php --ini
```

Select an extension binary that matches the target PHP version, CPU architecture, and thread safety configuration. **TS** denotes a thread-safe build; **NTS** denotes a non-thread-safe build. On Linux, also check compatibility with the target distribution and C library.

Download the matching ZIP from [GitHub Releases](https://github.com/bsy0318/sevenbridge/releases). It includes the module, a sample INI file, tests and license files. Linux packages are built on Debian Trixie with glibc.

| Platform | PHP builds | File to copy into `extension_dir` |
| --- | --- | --- |
| Windows x64 | 8.5 and 8.6, TS and NTS | `php_sevenbridge.dll` |
| Linux x86-64 | 8.5 and 8.6, TS and NTS | `sevenbridge.so` |

Standalone DLL and SO downloads include the platform and PHP build in their filenames. Check the original download against `SHA256SUMS` before renaming it to the filename above. Use `Get-FileHash -Algorithm SHA256 <file>` on Windows or `sha256sum --check --ignore-missing SHA256SUMS` on Linux.

### 2. Enable the extension

SevenBridge requires the `mbstring`, `pcre`, `date`, and `random` modules. Load `mbstring` before SevenBridge. Disable PECL mcrypt and any other compatibility extensions that define the same functions. Check the application for functions declared under the same names without an existence check.

Copy the supplied `conf.d/30-sevenbridge.ini` to the directory that PHP scans for additional INI files, or add the appropriate directive manually.

**Windows** · `php.ini`

```ini
extension=php_sevenbridge.dll
```

**Linux** · `conf.d/30-sevenbridge.ini`

```ini
extension=sevenbridge.so
```

### 3. Verify the installation

Restart the PHP processes that serve the application. Extract the installation package outside the public web root, then run the following commands from the extracted package directory or the source directory.

```sh
php --ri sevenbridge
php tests/run.php
```

Verify that `php --ri sevenbridge` reports `sevenbridge => enabled` and that all compatibility and extension checks pass.

## Build

The [CMake workflows](https://cmake.org/cmake/help/v3.25/manual/cmake-presets.7.html#workflow-preset) configure the build environment, compile the extension, run four CTest suites, and create the distribution package. If any test fails, the workflow terminates without creating a package.

### GitHub Actions

Run [Release](https://github.com/bsy0318/sevenbridge/actions/workflows/release.yml) on `main` to test all eight builds without publishing. To publish, push a tag such as `v1.1.0` that matches `SEVENBRIDGE_VERSION` in `sevenbridge.h`. Once every build passes, the workflow creates the release or updates its assets. Publishing a release in the GitHub UI also triggers the workflow.

### PowerShell

```powershell
.\build.ps1
```

| Command | Result |
| --- | --- |
| `.\build.ps1 -Help` | Show available build options |
| `.\build.ps1 -Preset windows` | Run the standard Windows workflow |
| `.\build.ps1 -Docker` | Build Linux packages for PHP 8.5.13 and 8.6 CLI |
| `.\build.ps1 -Docker -PhpImage php:8.6-cli` | Build one Linux package |
| `.\build.ps1 -All` | Run native and Docker builds |

By default, the script uses the preset for the current operating system. On Windows, the script also recognizes the `win-ts` and `win-nts` workflows defined in `CMakeUserPresets.json`. Run `cmake --list-presets` to list the available configurations.

### Windows with CMake

Windows builds require **CMake 3.25 or later**, an x64 MSVC Developer PowerShell environment with NMake, and a PHP development package that matches the target PHP version and thread safety configuration.

Set `PHP_DIR` and `PHP_SDK_DIR` to the PHP installation and development package directories, respectively, before configuring the build for the first time.

```powershell
$env:PHP_DIR = 'C:\php'
$env:PHP_SDK_DIR = 'C:\php-devel'
cmake --workflow --preset windows
```

### Linux with CMake

Linux builds require **CMake 3.25 or later**, a C11 compiler, Make, and the PHP development headers.

Ensure that the `php-config` executable in `PATH` corresponds to the target PHP installation.

```sh
cmake --workflow --preset linux
```

<details>
<summary><strong>Build individual targets or select a specific PHP installation</strong></summary>

```sh
cmake --preset linux -DPHP_CONFIG_EXECUTABLE=/opt/php/bin/php-config
cmake --build --preset linux --target check
ctest --preset linux --verbose
cpack --preset linux
```

On Windows, specify `-DPHP_EXECUTABLE=C:/php/php.exe` and `-DPHP_SDK_DIR=C:/php-devel` when configuring the `windows` preset. When changing the SDK in an existing build directory, use `--fresh` to reset the CMake configuration.

</details>

<details>
<summary><strong>Build a Linux ZIP or a standalone shared object with Docker</strong></summary>

```sh
docker build --target package --output type=local,dest=./dist .
docker build --build-arg PHP_IMAGE=php:8.5.13 --target artifact --output type=local,dest=./dist/linux-8.5.13-64-nts .
```

The default base image is `php:8.6-cli`. If the base image does not include `mbstring`, the Docker build installs `mbstring` without mbregex to test the PCRE2 fallback implementation.

</details>

<details>
<summary><strong>Use phpize or the standalone MSVC script</strong></summary>

On Linux, use `phpize` and `php-config` from the target PHP installation.

```sh
phpize
./configure --enable-sevenbridge
make -j2
php -d extension="$PWD/modules/sevenbridge.so" tests/run.php
```

On Windows, run the following command in an x64 MSVC Developer PowerShell environment.

```powershell
.\build-windows.ps1 -PhpDir C:\php -DevelDir C:\php-devel
```

</details>

### Package contents

CMake generates a versioned ZIP archive and its SHA-256 checksum file (`.sha256`) in `dist/`. Each archive contains the extension binary for the target platform, the license and contact information, a sample INI file, and the test scripts.

```text
SevenBridge-1.1.0-Linux-x86_64-php8.6.0-64-ts/
├── LICENSE
├── NOTICE
├── sevenbridge.so
├── conf.d/
│   └── 30-sevenbridge.ini
└── tests/
    ├── compat.php
    ├── disabled.php
    ├── ecb.php
    └── run.php
```

## API coverage

SevenBridge does not override built-in PHP functions. If PHP provides `mb_ereg()`, the function retains the return type and deprecation warnings of the installed PHP version.

The `mbereg()` alias follows the PHP 7 return-value convention for the length of a match.

| Area | Supported calls |
| --- | --- |
| Array iteration | `each()` |
| Standard library | `is_real()`, `restore_include_path()`, `hebrevc()`, `read_exif_data()` (requires the EXIF extension) |
| Magic quotes | `get_magic_quotes_gpc()`, `get_magic_quotes_runtime()`, `set_magic_quotes_runtime()` (magic quotes remain disabled) |
| Legacy regular expressions | `ereg()`, `eregi()`, `ereg_replace()`, `eregi_replace()`, `split()`, `spliti()` |
| Multibyte aliases | `mbereg()`, `mberegi()`, `mbereg_replace()`, `mberegi_replace()`, `mbsplit()`, `mbregex_encoding()`, `mbereg_match()`, and seven `mbereg_search*` functions |
| Missing mbregex functions | `mb_ereg*`, `mb_eregi*`, `mb_split()`, `mb_regex_encoding()`, `mb_regex_set_options()` |
| Date and encoding fallbacks | `strftime()`, `gmstrftime()`, `utf8_encode()`, `utf8_decode()` |
| Compatibility helpers | `safe_strftime()`, `safe_gmstrftime()`, `safe_mktime()`, `safe_gmmktime()`, `safe_utf8_encode()`, `safe_utf8_decode()`, `__legacy_*` |
| Rijndael functions | `mcrypt_create_iv()`, `mcrypt_get_block_size()`, `mcrypt_get_iv_size()`, `mcrypt_get_key_size()`, `mcrypt_encrypt()`, `mcrypt_decrypt()` |
| Static methods | `Legacy_Rijndael::blockSize()`, `Legacy_Rijndael::mcrypt_encrypt()`, `Legacy_Rijndael::mcrypt_decrypt()` |

<details>
<summary><strong>Behavior to check when migrating an application</strong></summary>

- **Array and object iteration:** `each()` returns the current array key and value and advances the internal pointer. At the end of the array, the function returns `false`. If the return value is assigned directly to `list()`, `each()` returns `null` at the end of the array to prevent a PHP 8 warning. For objects, the function processes ordinary public properties only.

- **Match results:** When a capture array is passed by reference, `mbereg()` and `mberegi()` return the byte length of the matched string, with a minimum return value of `1` on success. If no match is found, the functions clear the capture array, consistent with PHP 7.1–7.4. PHP 7.0 retained the existing array contents in this case.

- **Regular expressions:** If PHP is built without [mbregex](https://www.php.net/manual/en/migration86.deprecated.php), SevenBridge provides a UTF-8 fallback based on PCRE2. The fallback supports the `i`, `m`, `s`, `x`, `p`, and `r` options. Test Oniguruma-specific syntax, capture groups, replacement rules, and POSIX longest-match behavior using application data.

- **Date formatting and character encoding:** The date fallback supports common format specifiers and English month and weekday names. The encoding functions convert strings between ISO-8859-1 and UTF-8.

- **PHP language compatibility:** SevenBridge does not resolve the incompatibilities described in the [PHP 8 migration guide](https://www.php.net/manual/en/migration80.incompatible.php), including curly-brace string offsets, old-style constructors, static calls to non-static methods, `count(null)`, and calls to `mktime()` without arguments. These cases require changes to the application code.

</details>

## Security

> [!WARNING]
> CBC and ECB modes do not provide ciphertext authentication. Verify the authenticity of externally supplied ciphertext before processing it. Use [authenticated encryption](https://cheatsheetseries.owasp.org/cheatsheets/Cryptographic_Storage_Cheat_Sheet.html) for new data.

- **Keys and initialization vectors (IVs):** The [mcrypt compatibility functions](https://www.php.net/manual/en/function.mcrypt-encrypt.php) accept only keys of 16, 24, or 32 bytes. In CBC mode, the IV length must match the Rijndael block size (16, 24, or 32 bytes). If the previous implementation padded or truncated encryption keys, verify that SevenBridge can decrypt existing ciphertext before migration.

- **ECB mode:** SevenBridge permits ECB decryption by default but disables ECB encryption. If encryption is required for data exchange with a legacy system in a controlled environment, set `sevenbridge.allow_ecb_encrypt=1` in the PHP startup configuration. The setting cannot be changed at runtime with `ini_set()`.

- **Function execution and regular expressions:** SevenBridge does not provide `create_function()` or regular expression code evaluation. Function aliases do not invoke target functions disabled through `disable_functions` or user-defined functions declared under the same names. Do not use untrusted input directly as a regular expression pattern.

## Test matrix

| Role | PHP | Environment | Passed checks |
| --- | --- | --- | --- |
| PHP 7 reference | 7.0.33, 7.1.33, 7.2.34, 7.3.33, 7.4.33 | Linux or Windows | 52 per version |
| GitHub Actions | 8.5.13 and 8.6.0 | Windows x64 and Linux x86-64, TS and NTS | 4 CTest suites for each of 8 builds |
| Native extension | 8.5.13 | Windows x64 TS and NTS, Linux x86-64 NTS | 53 compatibility and load checks + 94 extension checks |
| PCRE2 fallback | 8.6.0 | Linux x86-64 TS without mbregex | 53 compatibility and load checks + 110 extension checks |

The build workflows also test disabled functions and the ECB encryption setting in separate PHP processes. To run these tests with SevenBridge loaded, execute the following commands.

```sh
php -d disable_functions=mb_ereg,each,utf8_encode,mcrypt_encrypt tests/disabled.php
php -d sevenbridge.allow_ecb_encrypt=1 tests/ecb.php
```

To verify the reference behavior on PHP 7, run `php tests/compat.php` with `mbstring` and mbregex enabled.

Before deploying SevenBridge, verify function return values, error handling, character encoding, date formatting, and the ability to decrypt existing ciphertext in the target application.

## License

SevenBridge is available for noncommercial use under the [PolyForm Noncommercial License 1.0.0](LICENSE).

**For commercial use**, email [webesnw@gmail.com](mailto:webesnw@gmail.com) to request a separate license.

---

<div align="center">
  <a href="#quick-start">Quick start</a> &nbsp;·&nbsp; <a href="README_KR.md">한국어 문서</a>
</div>
