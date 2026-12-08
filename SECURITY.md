# Security

## Supported versions

exelix has not reached 1.0. Fixes for vulnerabilities go into the latest 0.x version only; an older version is not
patched.

| version | supported |
|---|---|
| the latest 0.x | yes |
| any older | no |

## Reporting a vulnerability

Please do not report a vulnerability in a public issue, a pull request or a discussion.

Report it privately through GitHub: on the repository's **Security** tab, choose **Report a vulnerability**, and
describe what you found, the version or commit, the compiler and system, and a program that shows it, if you have one.
The report is seen by the maintainer alone until a fix is published.

You will hear back on the report there. Once a fix is ready, it is released, and the advisory is published with credit
to you, unless you ask otherwise.

## Scope

exelix is a library of headers that runs work on threads the program owns; it reads no input of its own and opens no
connection. What counts as a vulnerability here is chiefly a way for a correct use of the library to read or write
memory it should not, or to wait forever. A broken precondition, which a build with assertions reports and a release
build takes as given, is a bug of the calling program: [the preconditions](docs/reference/preconditions.md) list them.
