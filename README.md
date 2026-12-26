# Mori Display Manager

The display manager of a Mori session: it draws the login screen, authenticates through PAM, takes the virtual terminal, starts the Wayland session the user picks, and hands the screen back on logout. The package and the binary keep the name `cutefish-dm`, because that is the name the session's configuration and every packaging reference use.

## Dependencies

The base library of [cutefish-toolkit](https://github.com/cutefishos/cutefish-toolkit)
and PAM; `cutefish-compositor` at runtime. GoogleTest for the tests.

## Build

```shell
cmake -S . -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

A source install needs the login screen's user once:

```shell
sudo adduser --system --group --home /var/lib/cutefish-greeter cutefish-greeter
```

## Enable

```shell
sudo systemctl disable sddm
sudo systemctl enable cutefish-dm
```

To log a user in without a password once per boot, as a live system does,
add to `/etc/cutefish-dm.conf`:

```ini
[Autologin]
User=cutefish
# Optional; the default session otherwise.
Session=cutefish-wayland
# Optional: log the user in again whenever the session ends, unless it ended
# within five seconds of being shown.
Relogin=true
```

## Tests

```shell
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Part of Mori OS

Mori OS is a personal Linux distribution for people at home on a Mac. Its desktop
is derived from the [Cutefish](https://github.com/cutefishos) desktop, and this
repository is Mori's copy of
[`cutefishos/cutefish-dm`](https://github.com/cutefishos/cutefish-dm).

**Naming.** `cutefish-dm` is the executable name and the systemd unit it installs, and it is referenced by `mori-core`'s session entry and by the live image. Renaming it is a distribution-level change with a migration to write, not a README change.

**Provenance.** No commit was rewritten and no licence header was changed during
the migration, so `git log` and `git blame` in this repository still name the
original authors. The licence terms of each component and the record of what Mori
is built on live in
[`mori-os`](https://github.com/Morii-OS/mori-os) — see
[docs/architecture.md](https://github.com/Morii-OS/mori-os/blob/main/docs/architecture.md)
for how the pieces fit.

**Build.** This repository is compiled and tested by Mori's own continuous
integration, the reusable workflows in
[`Morii-OS/.github`](https://github.com/Morii-OS/.github), against Mori sources on
every push and pull request.

**Status.** Mori CI builds it and runs its 2 tests on every push and pull request. Mori publishes no download yet - no APT repository, no signing key of its own, no ISO to install from - so the way to use it is to build it from source.

**Contributing.** [How to send a change](https://github.com/Morii-OS/.github/blob/main/CONTRIBUTING.md) - [build guide](https://github.com/Morii-OS/mori-os/blob/main/docs/building.md) - [where to ask](https://github.com/Morii-OS/.github/blob/main/SUPPORT.md)

## License

BSD-3-Clause; see [LICENSE](LICENSE).
