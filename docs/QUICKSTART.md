# Dust Quickstart

Version: `v0.1.0-alpha`.

Dust is an early-stage native systems language. This quickstart covers the
supported bootstrap compiler, the smallest useful Dust program, project
scaffolding, and installing the toolchain on a host system.

For the project overview read the [README](README.md). For the document map read
[Documentation](docs/DOCUMENTATION.md). For design details read
[Architecture](docs/ARCHITECTURE.md).

## 1. Requirements

- A C11 compiler: GCC or Clang (`cc`, `gcc`, or `clang`).
- GNU Make.
- A native linker and standard binutils (`nm`, `file`, and the host `ld`).
- No Rust/Cargo, .NET, NuGet, package registry, or network access is required.

The verified host target is x86_64 Linux. The compiler emits portable C11 and
the `core`/`alloc` profiles can be compiled freestanding; embedded readiness is
not yet claimed.

## 2. Build from source

From the repository root:

```sh
make CC=cc bootstrap
build/dustc-bootstrap --version
build/dustc-bootstrap --help
```

The expected version output starts with:

```text
dustc-bootstrap 0.1.0-alpha
```

Run the full suite before trusting a local toolchain:

```sh
make CC=cc test
```

The suite covers C11 unit tests, CLI behavior, native end-to-end programs,
fuzz-smoke, Dust-source bootstrap fixtures, runtime profiles, and the
dependency-independence checks.

## 3. Run your first Dust program

```sh
build/dustc-bootstrap check examples/hello.dust
build/dustc-bootstrap build examples/hello.dust -o build/hello
build/hello
```

You can also build and run in one step:

```sh
build/dustc-bootstrap run examples/hello.dust
```

Inspect the compiler pipeline:

```sh
build/dustc-bootstrap lex examples/hello.dust
build/dustc-bootstrap parse examples/hello.dust
build/dustc-bootstrap hir examples/hello.dust
build/dustc-bootstrap dir examples/hello.dust
build/dustc-bootstrap emit examples/hello.dust --profile host
```

## 4. Create a project

```sh
build/dustc-bootstrap create hello_dust
cd hello_dust
../build/dustc-bootstrap run src/main.dust
../build/dustc-bootstrap test tests
```

`create` writes a `dust.toml`, a `src/main.dust`, a smoke test, and a
project-local `.gitignore`. It refuses to overwrite an existing directory.

## 5. Install Dust

### Install into your home directory (no root)

```sh
make CC=cc install PREFIX="$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
dustc-bootstrap --version
```

### Install system-wide

```sh
sudo make CC=cc install
```

The default prefix is `/usr/local`. The install places
`dustc-bootstrap` and a `dustc` compatibility symlink in `PREFIX/bin`, release
metadata in `PREFIX/share/doc/dust`, and examples/library sources in
`PREFIX/share/dust`.

### Staged installation (packaging)

`DESTDIR` is supported for package builders:

```sh
make CC=cc install DESTDIR="$PWD/build/stage" PREFIX=/usr/local
build/stage/usr/local/bin/dustc-bootstrap --version
```

### Build an installable release tarball

```sh
make CC=cc dist
```

This writes `build/dust-<version>-<os>-<arch>.tar.gz` containing a staged
installation tree. With the default prefix, unpack it at `/`:

```sh
sudo tar -C / -xzf build/dust-0.1.0-alpha-linux-x86_64.tar.gz
dustc-bootstrap --version
```

The GitHub **Build installable release** workflow runs the same packaging step.
Tagged `v*` releases also attach the tarball to the GitHub release.

## 6. Useful checks

```sh
make CC=cc test
make CC=cc check-independence
make CC=cc check-runtime-profile
make CC=cc fuzz-smoke
```

## 7. Troubleshooting

- **`cc: not found`** — install a C11 compiler or pass `CC=gcc`/`CC=clang`.
- **Native link failure** — inspect the compiler path selected by `DUST_CC`,
  `CC`, then `cc`; failed builds do not leave a new executable.
- **Sanitizer target skips** — `make test-sanitize` reports `SKIP` when the host
  compiler cannot link ASan/UBSan runtime libraries; this is expected on some
  systems.
- **Stale artifacts** — remove `build/` and rerun `make CC=cc bootstrap`; all
  generated outputs live there and are ignored by Git.

## Next reading

- [Documentation map](docs/DOCUMENTATION.md)
- [Language specification](SPEC.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Status matrix](STATUS.md)
- [Design notes](docs/design/)
- [Changelog](CHANGELOG.md)
