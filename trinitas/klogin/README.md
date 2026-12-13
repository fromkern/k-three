<!-- SPDX-License-Identifier: EUPL-1.2 -->
# klogin

Implemented: bounded passwd-format account parsing with native T27 uid/gid,
name/path validation and a host syntax-check frontend. Password contents are
never returned. Empty password fields do not enable login. No authentication
algorithm or privileged session operation is performed; all login attempts fail
closed. --check-user validates syntax only, not account existence or credentials.

Before a real login session, the kernel and klibc must provide trusted console
ownership, session/controlling-terminal control, credential and group changes,
secure credential storage and verified authentication, rate limiting, entropy,
constant-time secret comparison and explicit secret wiping. The caller must
ignore the entire account output after a parse error. No default password,
automatic root login, plaintext password comparison or unauthenticated shell
is installed in the root filesystem.
