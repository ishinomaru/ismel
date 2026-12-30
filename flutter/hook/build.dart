import 'dart:io';

import 'package:code_assets/code_assets.dart';
import 'package:hooks/hooks.dart';
import 'package:logging/logging.dart';
import 'package:native_toolchain_c/native_toolchain_c.dart';

/// Compiles the engine beside this package into the app.
void main(List<String> args) async {
  await build(args, (input, output) async {
    if (!input.config.buildCodeAssets) return;
    final os = input.config.code.targetOS;
    final source = input.packageRoot.resolve('../src/');
    // For the files that are added.
    output.dependencies.add(source);
    final windows = os == OS.windows;
    // Reads and transposes about a seventh faster. Not every linker of a
    // desktop can.
    final wholeProgram = os == OS.android || os == OS.iOS || os == OS.macOS;
    await CBuilder.library(
      name: 'ismel',
      assetName: 'src/bindings.dart',
      language: Language.cpp,
      std: 'c++17',
      // Android has none of its own to share.
      cppLinkStdLib: os == OS.android ? 'c++_static' : null,
      sources: [
        for (final file in Directory.fromUri(source).listSync())
          if (file.path.endsWith('.cpp'))
            '../src/${file.uri.pathSegments.last}',
        '../third_party/pugixml/pugixml.cpp',
      ],
      includes: ['../include', '../src', '../third_party/pugixml'],
      libraries: [if (os == OS.android || os == OS.linux) 'm'],
      defines: {
        'ISMEL_SHARED': null,
        'ISMEL_BUILDING': null,
        // Halves what a score takes, as in CMakeLists.txt.
        'PUGIXML_COMPACT': null,
      },
      flags: windows
          ? ['/utf-8', '/EHsc']
          : ['-fvisibility=hidden', if (wholeProgram) '-flto'],
    ).run(
      input: input,
      output: output,
      logger: Logger('')
        ..onRecord.listen((r) {
          // ignore: avoid_print
          if (r.level >= Level.WARNING) print(r.message);
        }),
    );
  });
}
