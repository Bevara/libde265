# libde265
This filter decodes HEVC (H.265) video streams using [libde265](https://github.com/strukturag/libde265).

## What it gives

The pictures leave on 8 bits in 4:2:0, the only format that the video encoders take: deeper
samples are rounded, the colours of 4:2:2 and 4:4:4 averaged. The filters that want them as
they are coded, up to 10 bits, say so with the property `NATV` on the stream that they send
(`vpcc` and `liblcevc`); the pictures of HEIF files leave that way too, for `yuvrgb`.

## The library

`lib/libde265.a` is libde265, unmodified, built with WebAssembly exceptions and on the
module's own copy of the C++ library, so that what it throws on a damaged video stays
inside the module, whatever the solver. `build_thirdparties.sh`, in the third-party
libraries of the player, builds it.

## Requirements

[CMake](https://cmake.org/) is used as a build system. To install it, follow
[Debian build instructions](developing_in_debian.md).

[Emscripten SDK](https://emscripten.org/) is required for building
WebAssembly artifacts. To install it, follow the
[Download and Install](https://emscripten.org/docs/getting_started/downloads.html)
guide:

```bash
cd $OPT

# Get the emsdk repo.
git clone https://github.com/emscripten-core/emsdk.git

# Enter that directory.
cd emsdk

# Download and install the latest SDK tools.
./emsdk install latest

# Make the "latest" SDK "active" for the current user. (writes ~/.emscripten file)
./emsdk activate latest
```

## Building the accessor

```bash
# Setup EMSDK and other environment variables. In practice EMSDK is set to be
# $OPT/emsdk.
source $OPT/emsdk/emsdk_env.sh

# Assuming you are in the root level of the cloned repo :
emcmake cmake .
emmake make
```

Once built, you can use and distribute libde265_1.wasm with your universal tags.

## Documentation

For more details, please visit our documentation at https://bevara.com/documentation/develop/.
