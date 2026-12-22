PHP_ARG_ENABLE([sevenbridge], [whether to enable sevenbridge],
  [AS_HELP_STRING([--enable-sevenbridge], [Build the legacy compatibility extension])],
  [yes])

if test "$PHP_SEVENBRIDGE" != "no"; then
  "$PHP_EXECUTABLE" -n "$srcdir/cmake/pack.php" "$abs_builddir/sb_runtime.h" || AC_MSG_ERROR([Could not prepare embedded runtime])
  PHP_NEW_EXTENSION([sevenbridge], [sevenbridge.c aliases.c standard.c methods.c optional.c modules.c mbregex.c rijndael.c regex.c dates.c runtime.c language.c arguments.c], [$ext_shared])
fi
