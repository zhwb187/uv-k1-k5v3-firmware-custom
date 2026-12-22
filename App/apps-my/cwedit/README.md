# CW Edit overlay app

The editor of [CW Contact](../cwcontact/README.md)'s CW message (64 characters). It
carries a configuration-proxy descriptor targeting CW Contact's message block, like
APRS Edit for APRS TX.

`0`-`9` multi-tap (letters, then the digit: `2` = A B C 2, `7` = P Q R S 7, `0` = space 0,
`1` = 1 /) · `UP`/`DOWN` move the cursor · `F` deletes before the cursor ·
`MENU` saves · `EXIT` discards the changes. When CW Contact launched it, both return there. Without
CW Contact installed it shows `NO CW CONTACT`.

Build: `./compile-app.sh cwedit`.
