# Releasing flocate

The source of truth for the program and package version is [VERSION](../VERSION).
Use a plain numeric version such as `0.2.0` in that file and prefix the Git
tag with `v`. Never reuse an existing release tag.

## Local checks

From a clean Debian or Ubuntu checkout, install the [build dependencies](../README.md#build-from-source)
and [optional converters](usage.md#testing-every-format). Packaging also uses
`dpkg-dev`, `binutils`, `tar`, `gzip` and `coreutils`.

```sh
make clean
make test
make test-all-formats
make test-dist
```

The packaging script stages files under a temporary directory. It uses
the host Debian architecture and generates the following files in `dist/`:

- A `.deb` with the executable, man page, Bash and Zsh completions, example
  config, usage guides and license.
- A `.tar.gz` containing the executable and supporting files for manual installation.
- A `.sha256` manifest covering both downloads.

The package tests verify checksums, unpack both formats, check metadata
and run indexing and search using each packaged executable. They do not
install software on the host. Keep generated packages out of Git.

## GitHub Releases

The [workflow](../.github/workflows/build.yml) runs on pull requests, pushes
to main, manual dispatch and pushed version tags. It tests the minimal and
interactive builds on AMD64 and ARM64 Linux. Each successful build uploads
an artifact to the workflow run. Only a matching version tag triggers the
publish job, after both builds pass. The publish job needs permission to
write repository contents.

1. Update `VERSION` if needed. Commit the changes and push the release
   commit to the default branch.
2. Check the build in GitHub Actions. Confirm the release commit is checked
   out and the working tree is clean.
3. Create and push the version tag.

```sh
tag="v$(cat VERSION)"
git tag -a "$tag" -m "flocate $tag" && git push origin "$tag"
```

4. Check [Releases](https://github.com/ndelgado7368/flocate/releases).
   The release should include both architectures and their checksum files.
   To retry a failed build, rerun the workflow from its existing tag event.
   A manual dispatch only builds and tests the packages.
