#ifndef BRIGHT_PKG_H
#define BRIGHT_PKG_H

/* Package manager (ADR 0011): repository publication, verified install and removal. */

#define PKG_OK              0
#define PKG_E_ARG         (-1)
#define PKG_E_NOTFOUND    (-2)
#define PKG_E_VERIFY      (-3)
#define PKG_E_FORMAT      (-4)
#define PKG_E_CONFLICT    (-5)
#define PKG_E_NOTINSTALLED (-6)
#define PKG_E_IO          (-7)
#define PKG_E_NOSPACE     (-8)

/* Writes the built-in repository (package file and catalogue) to the volume. */
int repo_publish(void);

/* Verifies a package against the catalogue and installs it in one transaction. */
int pkg_install(const char *name);

/* Removes every file of an installed package in one transaction. */
int pkg_remove(const char *name);

/* Tampers with the published package, checks that install rejects it, and republishes. Returns 0 on pass. */
int pkg_selftest(void);

#endif
