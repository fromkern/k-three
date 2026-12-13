/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_KLOGIN_H
#define TRINITAS_KLOGIN_H
#define TR_LOGIN_NAME 33
#define TR_LOGIN_PATH 162
#define TR_LOGIN_LINE 512
struct tr_account {
    char name[TR_LOGIN_NAME];
    long uid;
    long gid;
    char home[TR_LOGIN_PATH];
    char shell[TR_LOGIN_PATH];
};
/* Parse one passwd-format line, never authenticate or expose its password field.
 * 0 valid, -1 malformed/bound exceeded. A final LF is optional. */
int tr_account_parse(const char *line, long length, struct tr_account *account);
int tr_login_name_valid(const char *name);
/* Secure authentication backend is absent; denies every session request. */
int tr_login_authentication_available(void);
#endif
