# E10 engraving probe

See [the spec](../../Specs/E10-Engraving-Probe.md). Standalone; not part of the app or of CI.

Needs Verovio in `.dependencies/verovio`, as pinned by `cmake/fetch-dependencies.sh`.

From the repository root (`$B` is any build directory outside the repository):

    cmake -S .dependencies/verovio/cmake -B $B/verovio -DBUILD_AS_LIBRARY=ON -DNO_HUMDRUM_SUPPORT=ON \
          -DNO_ABC_SUPPORT=ON -DNO_PAE_SUPPORT=ON -DNO_GABC_SUPPORT=ON -DNO_MXL_SUPPORT=ON
    cmake --build $B/verovio --parallel 4
    cmake -S Research/EngravingProbe -B $B/probe -DCMAKE_BUILD_TYPE=Release -DVEROVIO_LIBRARY=$B/verovio/libverovio.dylib
    cmake --build $B/probe --parallel 4
    $B/probe/EngravingProbe_artefacts/Release/EngravingProbe .dependencies/verovio/data $B/pages \
          .dependencies/verovio/fonts/Leipzig/Leipzig.ttf

It writes the MusicXML, one SVG and PNG per page and a PDF per case. `NO_EDIT_SUPPORT=ON` does not compile as a
library in this release.
