/// What a score says about how it sounds, as plain facts in the order of its
/// measures: no repeat is played out, no tempo applied, and nothing is said of
/// how short a staccato is or how loud a forte. Times are from the start of a
/// measure, and they and lengths are in whole notes.
class Playback {
  /// From the JSON of the library.
  Playback.fromJson(Map<String, Object?> json)
    : instruments = _list(json, 'instruments', Instrument._),
      firstVerse = _strings(json['firstVerse']),
      tones = _tones(json['tones']),
      slides = _list(json, 'slides', Slide._),
      arpeggios = _list(json, 'arpeggios', Arpeggio._),
      alternations = _list(json, 'alternations', Alternation._),
      graces = _list(json, 'graces', Graces._),
      syllables = _list(json, 'syllables', Syllable._),
      dynamics = _list(json, 'dynamics', Dynamic._),
      wedges = _list(json, 'wedges', Wedge._),
      tempos = _list(json, 'tempos', Tempo._),
      swings = _list(json, 'swings', Swing._),
      chords = _list(json, 'chords', ChordSymbol._),
      sections = _list(json, 'sections', Section._),
      flow = _list(json, 'flow', Flow._),
      order = _ints(json['order']);

  /// By part.
  final List<Instrument> instruments;

  /// By part: the label of its first verse, or ''.
  final List<String> firstVerse;

  final List<Tone> tones;
  final List<Slide> slides;
  final List<Arpeggio> arpeggios;
  final List<Alternation> alternations;
  final List<Graces> graces;
  final List<Syllable> syllables;
  final List<Dynamic> dynamics;
  final List<Wedge> wedges;

  /// In order; at one time, the last written.
  final List<Tempo> tempos;
  final List<Swing> swings;

  /// In order; at one time, that of the first part.
  final List<ChordSymbol> chords;
  final List<Section> sections;

  /// By measure.
  final List<Flow> flow;

  /// The measures as they are played, with the repeats, endings and jumps.
  final List<int> order;

  static List<Tone> _tones(Object? json) {
    final x = (json! as List<Object?>).cast<num>();
    return [
      for (var i = 0; i < x.length; i += 8)
        Tone._(
          note: x[i].toInt(),
          key: x[i + 1].toInt(),
          length: x[i + 2].toDouble(),
          tied: x[i + 3].toDouble(),
          tuplet: x[i + 4] != 0,
          stroke: x[i + 5].toDouble(),
          articulations: x[i + 6].toInt(),
          slide: x[i + 7] < 0 ? null : x[i + 7].toInt(),
        ),
    ];
  }
}

typedef _Json = Map<String, Object?>;

List<T> _list<T>(_Json json, String name, T Function(_Json) read) => [
  for (final item in json[name]! as List<Object?>) read(item! as _Json),
];

List<int> _ints(Object? list) => (list! as List<Object?>).cast<int>();
List<String> _strings(Object? list) => (list! as List<Object?>).cast<String>();

extension on _Json {
  int i(String name) => this[name]! as int;
  double d(String name) => (this[name]! as num).toDouble();
  double? maybe(String name) => (this[name] as num?)?.toDouble();
  bool b(String name) => this[name] as bool? ?? false;
  String s(String name) => this[name] as String? ?? '';
}

class Instrument {
  Instrument._(_Json json)
    : program = json['program'] as int?,
      bank = json.i('bank'),
      volume = json.maybe('volume'),
      isPercussion = json.b('percussion');

  /// From 0, of General MIDI. Null when the file does not say.
  final int? program;

  /// From 0.
  final int bank;

  /// 0 to 1.
  final double? volume;
  final bool isPercussion;
}

/// In the order of the bits of [Tone.articulations].
enum Articulation {
  accent,
  strongAccent,
  softAccent,
  staccato,
  staccatissimo,
  spiccato,
  tenuto,
  detachedLegato,
  fermata,
  breath,
  caesura,
}

/// A note that sounds. Rests, notes marked dynamics="0" and the notes a tie
/// leads to are not among them.
class Tone {
  const Tone._({
    required this.note,
    required this.key,
    required this.length,
    required this.tied,
    required this.tuplet,
    required this.stroke,
    required this.articulations,
    required this.slide,
  });

  /// Its id in the score.
  final int note;

  /// Of percussion, the General MIDI drum.
  final int key;

  /// Of a grace note, as written.
  final double length;

  /// With all the notes tied to it.
  final double tied;
  final bool tuplet;

  /// How long each stroke of its tremolo is, or 0.
  final double stroke;
  final int articulations;

  /// Into [Playback.slides].
  final int? slide;

  bool has(Articulation a) => articulations & (1 << a.index) != 0;
}

/// The way from a note to another. MusicXML has no words for how it is played:
/// [style], [easeIn] and [easeOut] are the attributes gliss-style,
/// gliss-ease-in and gliss-ease-out that a converter may add, '' and 0 without
/// them.
class Slide {
  Slide._(_Json json)
    : from = json.i('from'),
      toKey = json.i('toKey'),
      isGlissando = json.b('glissando'),
      style = json.s('style'),
      easeIn = json.i('easeIn'),
      easeOut = json.i('easeOut');

  /// The note it leaves: the tone's own, or one tied to it.
  final int from;
  final int toKey;

  /// Else a slide.
  final bool isGlissando;
  final String style;
  final int easeIn;
  final int easeOut;
}

// Notes from here on are indexes into Playback.tones.

class Arpeggio {
  Arpeggio._(_Json json) : down = json.b('down'), notes = _ints(json['notes']);

  final bool down;
  final List<int> notes;
}

/// A tremolo between two chords.
class Alternation {
  Alternation._(_Json json)
    : first = _ints(json['first']),
      second = _ints(json['second']);

  final List<int> first;
  final List<int> second;
}

/// Grace notes together before a chord or rest, or after it.
class Graces {
  Graces._(_Json json)
    : after = json.b('after'),
      slash = json.b('slash'),
      chords = [
        for (final chord in json['chords']! as List<Object?>) _ints(chord),
      ],
      written = json.d('written'),
      principal = _ints(json['principal']),
      principalLength = json.maybe('principalLength'),
      principalTuplet = json.b('principalTuplet');

  final bool after;

  /// Whether the first of them has one.
  final bool slash;
  final List<List<int>> chords;

  /// The length of the first.
  final double written;
  final List<int> principal;

  /// Null when there is none.
  final double? principalLength;
  final bool principalTuplet;
}

/// Where a syllable is in its word.
enum SyllablePlace { single, begin, middle, end }

class Syllable {
  Syllable._(_Json json)
    : notes = _ints(json['notes']),
      verse = json.s('verse'),
      text = json.s('text'),
      place = SyllablePlace.values.byName(json.s('place'));

  /// Of the chord it is sung on.
  final List<int> notes;

  /// The label, '1' when there is none.
  final String verse;
  final String text;
  final SyllablePlace place;
}

class Dynamic {
  Dynamic._(_Json json)
    : part = json.i('part'),
      staff = json.i('staff'),
      measure = json.i('measure'),
      at = json.d('at'),
      text = json.s('text'),
      sound = json.maybe('sound');

  final int part;

  /// From 1.
  final int staff;
  final int measure;
  final double at;

  /// 'mf', 'sfz', or what the file has.
  final String text;

  /// A percentage of velocity 90, as given.
  final double? sound;
}

/// A hairpin.
class Wedge {
  Wedge._(_Json json)
    : part = json.i('part'),
      staff = json.i('staff'),
      measure = json.i('measure'),
      at = json.d('at'),
      toMeasure = json.i('toMeasure'),
      to = json.d('to'),
      louder = json.b('louder'),
      isClosed = json.b('closed'),
      isWords = json.b('words');

  final int part;

  /// From 1.
  final int staff;
  final int measure;
  final double at;
  final int toMeasure;
  final double to;
  final bool louder;

  /// Whether the file says where it ends.
  final bool isClosed;

  /// Written as "cresc.", "dim." or the like, and never closed.
  final bool isWords;
}

class Tempo {
  Tempo._(_Json json)
    : measure = json.i('measure'),
      at = json.d('at'),
      bpm = json.d('bpm');

  final int measure;
  final double at;

  /// Quarter notes in a minute.
  final double bpm;
}

class Swing {
  Swing._(_Json json)
    : measure = json.i('measure'),
      at = json.d('at'),
      unit = json.s('unit'),
      first = json.d('first'),
      second = json.d('second');

  final int measure;
  final double at;

  /// 'eighth' or '16th'.
  final String unit;

  /// The shares of the two; even is straight.
  final double first;
  final double second;
}

class ChordSymbol {
  ChordSymbol._(_Json json)
    : part = json.i('part'),
      measure = json.i('measure'),
      at = json.d('at'),
      root = json.i('root'),
      bass = json.i('bass'),
      kind = json.s('kind'),
      degrees = _list(json, 'degrees', ChordDegree._);

  final int part;
  final int measure;
  final double at;

  /// Sounding pitch classes from C, -1 for none.
  final int root;
  final int bass;

  /// As in MusicXML; 'none' for no chord.
  final String kind;
  final List<ChordDegree> degrees;
}

class ChordDegree {
  ChordDegree._(_Json json)
    : value = json.i('value'),
      alter = json.i('alter'),
      type = json.s('type');

  final int value;
  final int alter;

  /// 'add', 'alter' or 'subtract'.
  final String type;
}

/// Where a rehearsal mark stands.
class Section {
  Section._(_Json json)
    : measure = json.i('measure'),
      at = json.d('at'),
      label = json.s('label');

  final int measure;
  final double at;
  final String label;
}

enum Jump { daCapo, dalSegno }

enum JumpUntil { end, fine, coda }

/// The signs in a measure that lead on to another than the next.
class Flow {
  Flow._(_Json json)
    : startsRepeat = json.b('startsRepeat'),
      endsRepeat = json['endsRepeat'] as int? ?? 0,
      endings = json['endings'] == null ? const [] : _ints(json['endings']),
      startsEnding = json['endings'] != null,
      stopsEnding = json.b('stopsEnding'),
      segno = json.b('segno'),
      coda = json.b('coda'),
      fine = json.b('fine'),
      toCoda = json.b('toCoda'),
      jump = json['jump'] == null ? null : Jump.values.byName(json.s('jump')),
      until = json['until'] == null
          ? JumpUntil.end
          : JumpUntil.values.byName(json.s('until'));

  final bool startsRepeat;

  /// How often it is played in all, or 0.
  final int endsRepeat;

  /// The times an ending that starts is for.
  final List<int> endings;
  final bool startsEnding;
  final bool stopsEnding;
  final bool segno;
  final bool coda;
  final bool fine;
  final bool toCoda;
  final Jump? jump;
  final JumpUntil until;
}
