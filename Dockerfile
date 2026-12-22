ARG PHP_IMAGE=php:8.6-cli
FROM ${PHP_IMAGE} AS base
RUN if ! php --ri mbstring >/dev/null; then \
        docker-php-ext-configure mbstring --disable-mbregex \
        && docker-php-ext-install -j2 mbstring; \
    fi

FROM base AS cmake-build
RUN apt-get update && apt-get install -y --no-install-recommends cmake
WORKDIR /tmp/sevenbridge
COPY CMakeLists.txt CMakePresets.json LICENSE NOTICE *.h *.c ./
COPY cmake/ cmake/
COPY tests/ tests/
COPY tools/ tools/
RUN cmake --workflow --preset linux

FROM scratch AS package
COPY --from=cmake-build /tmp/sevenbridge/dist/*.zip* /

FROM base AS build
WORKDIR /tmp/sevenbridge
COPY config.m4 *.h *.c ./
RUN phpize && ./configure --enable-sevenbridge \
    CFLAGS="-O2 -Wall -Wextra -Wno-unused-parameter -Werror=implicit-function-declaration -fstack-protector-strong -D_FORTIFY_SOURCE=2" \
    LDFLAGS="-Wl,-z,relro,-z,now,-z,noexecstack" \
    && make -j2 && strip --strip-unneeded modules/sevenbridge.so \
    && php -d extension="$PWD/modules/sevenbridge.so" --ri sevenbridge
COPY tests/ tests/
RUN php -d extension="$PWD/modules/sevenbridge.so" tests/run.php \
    && php -d extension="$PWD/modules/sevenbridge.so" tests/removed.php \
    && php -d extension="$PWD/modules/sevenbridge.so" -d disable_functions=mb_ereg,each,utf8_encode,mcrypt_encrypt tests/disabled.php \
    && php -d extension="$PWD/modules/sevenbridge.so" -d sevenbridge.allow_ecb_encrypt=1 tests/ecb.php

FROM scratch AS artifact
COPY --from=build /tmp/sevenbridge/modules/sevenbridge.so /sevenbridge.so
COPY LICENSE NOTICE /

FROM base AS runtime
COPY LICENSE NOTICE /usr/local/share/licenses/sevenbridge/
COPY --from=build /tmp/sevenbridge/modules/sevenbridge.so /tmp/sevenbridge.so
RUN mv /tmp/sevenbridge.so "$(php-config --extension-dir)/sevenbridge.so" \
    && docker-php-ext-enable sevenbridge && php --ri sevenbridge
