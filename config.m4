PHP_ARG_ENABLE([sevenbridge], [whether to enable sevenbridge],
  [AS_HELP_STRING([--enable-sevenbridge], [Build the legacy compatibility extension])],
  [yes])

if test "$PHP_SEVENBRIDGE" != "no"; then
  PHP_NEW_EXTENSION([sevenbridge], [sevenbridge.c aliases.c standard.c methods.c optional.c modules.c mbregex.c rijndael.c regex.c dates.c], [$ext_shared])
  PHP_ADD_EXTENSION_DEP([sevenbridge], [mbstring])
fi
