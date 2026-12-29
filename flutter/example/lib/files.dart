import 'dart:convert';
import 'dart:typed_data';

import 'package:archive/archive.dart';
import 'package:xml/xml.dart';

/// The MusicXML of a file, taken out of its container when it is an .mxl.
Uint8List musicXmlOf(Uint8List file) {
  if (file.length < 2 || file[0] != 0x50 || file[1] != 0x4B) return file;
  final archive = ZipDecoder().decodeBytes(file);
  Uint8List? read(String name) => archive.findFile(name)?.readBytes();
  final container = read('META-INF/container.xml');
  final path = container == null
      ? null
      : XmlDocument.parse(utf8.decode(container, allowMalformed: true))
            .findAllElements('rootfile', namespace: '*')
            .firstOrNull
            ?.getAttribute('full-path');
  final score = path == null ? null : read(path);
  if (score == null) throw const FormatException('no score in the file');
  return score;
}
