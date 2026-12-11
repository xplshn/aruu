/* see LICENSE file for copyright and license details */
#ifndef ARUU_PASSWD_H
#define ARUU_PASSWD_H

#include <pwd.h>
#include <sys/types.h>

struct pwdb_entry {
  char *name;
  char *hash;
  uid_t uid;
  gid_t gid;
};

int pw_nocore(void);
int pw_check(const struct passwd *pw, const char *pass);
int pwdb_lookup(struct pwdb_entry *ent, const char *name);

#define PW_SALT_MAX 64
int pw_newsalt(char *salt, size_t salt_sz);
int pw_gensalt_cipher(char *salt, size_t salt_sz, const char *prefix, size_t rand_len);
int pwdb_update(const char *name, const char *newhash);
int pw_update_file(const char *path, const char *name, const char *newhash);
/* passwd and the databases written again from master.passwd (mkdb_<os>.c). 0, or -1 said on stderr */
int pw_mkdb(void);
int pw_update_master(const char *name, const char *newhash);

/* a backend per system: where the hash is when the passwd entry holds x.
 * pw_shadow_hash returns null with errno 0 when there is no entry;
 * pw_shadow_update returns 1 when the hash belongs in the passwd file */
char *pw_shadow_hash(const char *name);
int   pw_shadow_update(const char *name, const char *newhash);

#endif
