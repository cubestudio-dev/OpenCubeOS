<!-- SPDX-License-Identifier: Apache-2.0 -->
# Application dictionary - File and text tools (21)

### awk

| Field | Value |
|---|---|
| Name | awk |
| Category | File and text tools |
| Function | pattern scanning and processing |
| Usage | `awk '{print $N\|NF\|NR}' [/pat/] [file]` |
| Return codes | 0 |

**Executed example**:

```
awk
usage: awk '{print $N|NF|NR}' [/pat/] [file]
ush> 
```

### cat

| Field | Value |
|---|---|
| Name | cat |
| Category | File and text tools |
| Function | print file contents |
| Return codes | 0 |

**Executed example**:

```
cat
ush> 
```

### chmod

| Field | Value |
|---|---|
| Name | chmod |
| Category | File and text tools |
| Function | change file permissions |
| Return codes | 0 |

**Executed example**:

```
chmod
usage: chmod <mode> <path>   (mode in octal, e.g. 644)
ush> 
```

### chown

| Field | Value |
|---|---|
| Name | chown |
| Category | File and text tools |
| Function | change file owner |
| Return codes | 0 |

**Executed example**:

```
chown
usage: chown <uid>[:<gid>] <path>
ush> 
```

### cp

| Field | Value |
|---|---|
| Name | cp |
| Category | File and text tools |
| Function | copy files |
| Return codes | 0, 1 |

**Executed example**:

```
cp
usage: cp <src> <dst>
ush> 
```

### df

| Field | Value |
|---|---|
| Name | df |
| Category | File and text tools |
| Function | report filesystem free space |
| Return codes | 0 |

**Executed example**:

```
df
Filesystem     Mount     Size     Used    Avail  Use%
ramfs          /         1280100        9 files (kernel df for full mount table)
ush> 
```

### du

| Field | Value |
|---|---|
| Name | du |
| Category | File and text tools |
| Function | report file space usage |
| Return codes | 0 |

**Executed example**:

```
du
9423012 bytes  335 files  /
ush> 
```

### grep

| Field | Value |
|---|---|
| Name | grep |
| Category | File and text tools |
| Function | search text in files |
| Return codes | 0 |

**Executed example**:

```
grep
usage: grep <pattern>
ush> 
```

### head

| Field | Value |
|---|---|
| Name | head |
| Category | File and text tools |
| Function | show the first lines of a file |
| Return codes | 0 |

**Executed example**:

```
head
ush> 
```

### ln

| Field | Value |
|---|---|
| Name | ln |
| Category | File and text tools |
| Function | create links |
| Hidden parameters | hidden parameter, not a public interface; compatibility is not guaranteed: `-s` |
| Return codes | 0 |

**Executed example**:

```
ln
usage: ln <old> <new> | ln -s <abs-target> <linkpath>
ush> 
```

### ls

| Field | Value |
|---|---|
| Name | ls |
| Category | File and text tools |
| Function | list directory contents |
| Return codes | 0 |

**Executed example**:

```
ls
d tmp
- OCRMECL.BIN
- OCBL.EFI
d lib
d l1apps
- efi.img
- BOOTX64.EFI
- boot.catalog
d boot
ush> 
```

### mkdir

| Field | Value |
|---|---|
| Name | mkdir |
| Category | File and text tools |
| Function | create a directory |
| Return codes | 0 |

**Executed example**:

```
mkdir
usage: mkdir <path>
ush> 
```

### mv

| Field | Value |
|---|---|
| Name | mv |
| Category | File and text tools |
| Function | move/rename files |
| Return codes | 0, 1 |

**Executed example**:

```
mv
usage: mv <src> <dst>
ush> 
```

### rm

| Field | Value |
|---|---|
| Name | rm |
| Category | File and text tools |
| Function | remove files |
| Return codes | 0 |

**Executed example**:

```
rm
usage: rm <file>
ush> 
```

### rmdir

| Field | Value |
|---|---|
| Name | rmdir |
| Category | File and text tools |
| Function | remove an empty directory |
| Return codes | 0 |

**Executed example**:

```
rmdir
usage: rmdir <path>
ush> 
```

### sort

| Field | Value |
|---|---|
| Name | sort |
| Category | File and text tools |
| Function | sort lines |
| Return codes | 0 |

**Executed example**:

```
sort
ush> 
```

### stat

| Field | Value |
|---|---|
| Name | stat |
| Category | File and text tools |
| Function | show file metadata |
| Return codes | 0 |

**Executed example**:

```
stat
usage: stat <path>
ush> 
```

### tail

| Field | Value |
|---|---|
| Name | tail |
| Category | File and text tools |
| Function | show the last lines of a file |
| Return codes | 0 |

**Executed example**:

```
tail
ush> 
```

### touch

| Field | Value |
|---|---|
| Name | touch |
| Category | File and text tools |
| Function | create an empty file / update mtime |
| Return codes | 0 |

**Executed example**:

```
touch
usage: touch <file>
ush> 
```

### uniq

| Field | Value |
|---|---|
| Name | uniq |
| Category | File and text tools |
| Function | drop repeated adjacent lines |
| Return codes | 0 |

**Executed example**:

```
uniq
ush> 
```

### wc

| Field | Value |
|---|---|
| Name | wc |
| Category | File and text tools |
| Function | count lines/words/bytes |
| Return codes | 0 |

**Executed example**:

```
wc
0 0 0
ush> 
```
