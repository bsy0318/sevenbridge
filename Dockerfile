ARG PHP_IMAGE=php:8.6-cli
FROM ${PHP_IMAGE} AS base

FROM base AS cmake-build
RUN apt-get update && apt-get install -y --no-install-recommends cmake
WORKDIR /tmp/sevenbridge
COPY CMakeLists.txt CMakePresets.json LICENSE NOTICE *.h *.c ./
COPY cmake/ cmake/
COPY tests/ tests/
RUN cmake --workflow --preset linux

FROM scratch AS package
COPY --from=cmake-build /tmp/sevenbridge/dist/*.zip* /

FROM base AS build
WORKDIR /tmp/sevenbridge
COPY config.m4 *.h *.c ./
COPY cmake/ cmake/
RUN phpize && ./configure --enable-sevenbridge \
    CFLAGS="-O2 -Wall -Wextra -Wno-unused-parameter -Werror=implicit-function-declaration -fstack-protector-strong -D_FORTIFY_SOURCE=2" \
    LDFLAGS="-Wl,-z,relro,-z,now,-z,noexecstack" \
    && make -j2 && strip --strip-unneeded modules/sevenbridge.so \
    && php -d extension="$PWD/modules/sevenbridge.so" --ri sevenbridge
COPY tests/ tests/
RUN php -d extension="$PWD/modules/sevenbridge.so" tests/run.php \
    && php -d extension="$PWD/modules/sevenbridge.so" tests/removed.php \
    && php -d extension="$PWD/modules/sevenbridge.so" tests/surface.php \
    && php -d extension="$PWD/modules/sevenbridge.so" tests/standalone.php \
    && php -d extension="$PWD/modules/sevenbridge.so" tests/arguments.php \
    && php -d extension="$PWD/modules/sevenbridge.so" tests/constants.php \
    && php -d extension="$PWD/modules/sevenbridge.so" -d opcache.enable_cli=1 tests/language.php \
    && php -d extension="$PWD/modules/sevenbridge.so" -d disable_functions=mb_ereg,each,utf8_encode,mcrypt_encrypt,create_function,filter_var,xmlrpc_decode tests/disabled.php \
    && php -d extension="$PWD/modules/sevenbridge.so" -d sevenbridge.allow_ecb_encrypt=1 tests/ecb.php
RUN for minor in 0 1 2 3 4; do \
        php -d extension="$PWD/modules/sevenbridge.so" -d sevenbridge.php7_version=7.$minor tests/parity.php || exit 1; \
    done

FROM scratch AS artifact
COPY --from=build /tmp/sevenbridge/modules/sevenbridge.so /sevenbridge.so
COPY LICENSE NOTICE /

FROM base AS inventory
RUN apt-get update && apt-get install -y --no-install-recommends libssl-dev libonig-dev \
    && docker-php-ext-configure ftp --with-ftp-ssl && docker-php-ext-install -j2 ftp mbstring

FROM base AS runtime
COPY LICENSE NOTICE /usr/local/share/licenses/sevenbridge/
COPY --from=build /tmp/sevenbridge/modules/sevenbridge.so /tmp/sevenbridge.so
RUN mv /tmp/sevenbridge.so "$(php-config --extension-dir)/sevenbridge.so" \
    && docker-php-ext-enable sevenbridge && php --ri sevenbridge
