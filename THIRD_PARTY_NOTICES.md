# Third-party components

The native interface links dynamically to Qt 6.12.0 (QtCore, QtGui, QtWidgets and deployment plug-ins). QtTest is included for the test executable. The installed Qt notices are copied under LICENSES/Qt. Qt source and license information: https://code.qt.io/qt/ and https://www.qt.io/licensing/open-source-lgpl-obligations.

The Windows build uses MinGW GCC 15.2.0 runtime DLLs, including libstdc++, libgcc and winpthreads. GCC runtime sources and license information: https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html and https://www.mingw-w64.org/.

Python training uses Ultralytics and its dependencies installed separately through pip. Upstream source and license: https://github.com/ultralytics/ultralytics. Dataset provenance is recorded in datasets/bottle/manifest.json; original image rights remain with their owners.

Annotation uses the official LabelMe 7.8.1 application installed separately in a Python environment. Product integration launches its public CLI and converts saved JSON files; it does not embed LabelMe internals. Source and GPL-3.0 license: https://github.com/wkentaro/labelme. Only the optional pinned-version widget test imports private LabelMe UI classes.

INT8 export and inference use ONNX and ONNX Runtime, installed separately through pip. Upstream sources: https://github.com/onnx/onnx (Apache-2.0) and https://github.com/microsoft/onnxruntime (MIT).
