# Vendored dependencies

The sources in this directory are committed directly to this repository. A
normal clone contains all build dependencies; do not run `git submodule`.

| Directory | Upstream | Vendored revision |
| --- | --- | --- |
| `lib60870` | <https://github.com/m-unkel/lib60870> | `34de9c833a40e02e053e9e8aaa6242eb12a895af` plus the existing project patches |
| `pybind11` | <https://github.com/pybind/pybind11> | `a2e59f0e7065404b44dfe92a28aca47ba1378dc4` (`v2.13.6`) |
| `catch` | <https://github.com/catchorg/Catch2> | `2b60af89e23d28eefc081bc930831ee9d45ea58b` (`v3.8.1`) |
| `mbedtls` | <https://github.com/Mbed-TLS/mbedtls> | `e185d7fd85499c8ce5ca2a54f5cf8fe7dbe3f8df` (`v3.6.5`) |
| `mbedtls/framework` | <https://github.com/Mbed-TLS/mbedtls-framework> | `457996474728cb8e968ed21953b72f74d2f536b2` |

Keep the upstream license files when updating a dependency. Replace the
directory contents with the desired upstream revision, preserve any documented
project patches, and commit the resulting files as ordinary repository files.
