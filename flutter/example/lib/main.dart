import 'dart:async';
import 'dart:io';
import 'dart:math';

import 'package:file_selector/file_selector.dart';
import 'package:flutter/scheduler.dart';
import 'package:flutter/services.dart';
import 'package:material_ui/material_ui.dart';
import 'package:ismel_flutter/ismel_flutter.dart';

import 'files.dart';

const samples = [
  'auld_lang_syne',
  'japanese_lyrics',
  'sample_2parts',
  'dynamics',
  'grace',
  'arpeggio',
  'everything',
  'tab',
];

/// The ways a score is laid out.
enum Arrangement {
  column(Icons.view_agenda_outlined, 'Systems'),
  row(Icons.view_column_outlined, 'One endless system'),
  pages(Icons.auto_stories_outlined, 'Pages');

  const Arrangement(this.icon, this.label);

  final IconData icon;
  final String label;
}

/// How an endless system follows what is played, and where the line is.
enum Following {
  turns('Turn', ScoreFollow.turns),
  centre('Line in the middle', ScoreFollow.line, 0.5),
  left('Line at the left', ScoreFollow.line, 0.2);

  const Following(this.label, this.follow, [this.lineAt = 0.5]);

  final String label;
  final ScoreFollow follow;
  final double lineAt;
}

void main(List<String> args) =>
    runApp(ExampleApp(path: args.isEmpty ? null : args.first));

class ExampleApp extends StatelessWidget {
  const ExampleApp({this.path, super.key});

  final String? path;

  @override
  Widget build(BuildContext context) => MaterialApp(
    title: 'ISMEL example',
    theme: ThemeData(colorSchemeSeed: Colors.indigo),
    darkTheme: ThemeData(
      colorSchemeSeed: Colors.indigo,
      brightness: Brightness.dark,
    ),
    home: ScorePage(path: path),
  );
}

class ScorePage extends StatefulWidget {
  const ScorePage({this.path, super.key});

  final String? path;

  @override
  State<ScorePage> createState() => _ScorePageState();
}

class _ScorePageState extends State<ScorePage>
    with SingleTickerProviderStateMixin {
  Score? _score;

  /// [_score] as it is shown. Its notes have the same ids.
  Score? _shown;
  int _semitones = 0;
  bool _concertPitch = false;
  bool _solfege = false;
  double _lyricScale = 1;
  String _name = '';
  ScoreLayout? _layout;

  /// What [_layout] was made for.
  double? _width;
  final _layoutTime = ValueNotifier(Duration.zero);
  Duration _readTime = Duration.zero;

  ScoreTexts _texts = ScoreTexts(const ScoreTheme());
  double _space = 8;
  Arrangement _arrangement = Arrangement.column;
  Following _following = Following.turns;

  /// The size of the view, for [_fitHeight].
  Size _viewSize = Size.zero;
  List<bool> _parts = const [];
  int? _selected;

  /// The part picked out by a tap on its name or clef.
  int? _own;

  /// The measures of a loop: the first, and that after the last.
  ({int first, int end})? _loop;

  /// A note and which of its lyrics.
  (int, int)? _lyric;
  // In bytes of whole scores.
  static const _mostUndo = 50 << 20;
  final _undo = <({Uint8List xml, int? selected})>[];

  /// Silent playback, to see the cursor move.
  final _cursor = ValueNotifier<ScoreCursor?>(null);
  Ticker? _ticker;
  final _playhead = Playhead();
  double _startedAt = 0;

  /// For [_layout], when a line is followed.
  FollowPath? _path;

  /// Counts the files opened, so that a slow one does not replace a later one.
  int _opened = 0;
  final _view = ScoreViewController();
  final _focus = FocusNode();

  @override
  void initState() {
    super.initState();
    final path = widget.path;
    unawaited(
      path == null
          ? _openSample(samples.first)
          : _open(path, () => File(path).readAsBytes()),
    );
  }

  @override
  void didChangeDependencies() {
    super.didChangeDependencies();
    final colors = Theme.of(context).colorScheme;
    final theme = ScoreTheme(
      color: colors.onSurface,
      selected: colors.primary,
      cursor: colors.primary.withValues(alpha: 0.3),
      paper: colors.surfaceContainerLowest,
    );
    if (theme == _texts.theme) return;
    final old = _texts;
    _texts = ScoreTexts(theme);
    _layout = null;
    // It is drawn with until the next frame is built.
    WidgetsBinding.instance.addPostFrameCallback((_) => old.dispose());
  }

  @override
  void dispose() {
    _ticker?.dispose();
    _cursor.dispose();
    _layoutTime.dispose();
    _view.dispose();
    _focus.dispose();
    _texts.dispose();
    super.dispose();
  }

  Future<void> _openSample(String name) => _open(
    name,
    () async =>
        (await rootBundle.load('assets/$name.musicxml')).buffer.asUint8List(),
  );

  Future<void> _pick() async {
    final file = await openFile();
    if (file != null) await _open(file.name, file.readAsBytes);
  }

  Future<void> _open(String name, Future<Uint8List> Function() read) async {
    final turn = ++_opened;
    try {
      final file = await read();
      if (!mounted || turn != _opened) return;
      final xml = musicXmlOf(file);
      final watch = Stopwatch()..start();
      final score = Score.parse(xml);
      setState(() {
        _readTime = watch.elapsed;
        _name = name;
        _score = score;
        _shown = null;
        _parts = List.filled(score.partNames.length, true);
        _selected = _own = _loop = _lyric = null;
        _layout = null;
        _undo.clear();
        _stop();
        _cursor.value = null;
      });
    } on Object catch (e) {
      // A damaged .mxl can throw an Error.
      if (mounted && turn == _opened) _say('$name: $e');
    }
  }

  void _say(String text) => ScaffoldMessenger.of(context)
    ..hideCurrentSnackBar()
    ..showSnackBar(SnackBar(content: Text(text)));

  ScoreLayout _layoutFor(Score score, double width) {
    final old = _layout;
    if (old != null && _width == width) return old;
    _path = null;
    final watch = Stopwatch()..start();
    final shown = _shown ??= _semitones == 0 && !_concertPitch
        ? score
        : score.transposed(semitones: _semitones, concertPitch: _concertPitch);
    final layout = ScoreLayout(
      shown,
      width: width,
      page: _arrangement == Arrangement.pages
          ? shown.pageSize ?? const PageSize()
          : null,
      fileBreaks: _arrangement == Arrangement.pages,
      parts: _parts,
      lyricScale: _lyricScale,
      solfege: _solfege ? Solfege.latin : null,
      measureText: _texts.measure,
    );
    final time = watch.elapsed;
    // The bar that shows it is built already.
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) _layoutTime.value = time;
    });
    _width = width;
    return _layout = layout;
  }

  // ---- Playback ------------------------------------------------------------

  bool get _playing => _ticker?.isActive ?? false;

  void _stop() => _ticker?.stop();

  void _togglePlaying() => setState(() {
    if (_playing) return _stop();
    final note = _selectedNote;
    final loop = _loop;
    final from = note != null
        ? note.start
        : loop != null
        ? _startOf(loop.first)
        : _wholesTo(_cursor.value?.time);
    _playhead.set(_startedAt = from * _msOfWhole);
    (_ticker ??= createTicker(_tick)).start();
  });

  /// At 100 quarter notes a minute, straight through.
  static const _msOfWhole = 4 * 60000 / 100;

  double _startOf(int measure) => _score?.measureStart(measure) ?? 0;

  double _wholesTo(ScoreTime? time) =>
      time == null ? 0 : _startOf(time.measure) + time.at;

  void _tick(Duration elapsed) {
    final score = _score;
    final layout = _layout;
    if (score == null || layout == null) return;
    var played = _startedAt + elapsed.inMicroseconds / 1000;
    final loop = _loop;
    final from = loop == null ? 0.0 : _startOf(loop.first) * _msOfWhole;
    final end = _startOf(loop?.end ?? score.measureCount) * _msOfWhole;
    if (loop != null && played >= end) {
      played = from + (played - from) % (end - from);
    } else if (played >= end) {
      setState(_stop);
      _cursor.value = null;
      return;
    }
    final ms = _playhead.advance(elapsed, played);
    _cursor.value = ScoreCursor(
      score.timeAt(ms / _msOfWhole),
      x: layout.endless && _following.follow == ScoreFollow.line
          ? (_path ??= FollowPath(
              layout,
              duration: _startOf(score.measureCount) * _msOfWhole,
              timeAt: (ms) => score.timeAt(ms / _msOfWhole),
            )).xAt(ms)
          : null,
    );
  }

  // ---- Edits ---------------------------------------------------------------

  void _edit(EditResult Function(Score score, Note note) edit) {
    final score = _score;
    final note = _selectedNote;
    if (score == null || note == null) return;
    final before = (xml: score.toXml(), selected: _selected);
    final result = edit(score, note);
    if (result.error case final error?) return _say(error.name);
    setState(() {
      _undo.add(before);
      while (_undo.length > 1 &&
          _undo.fold(0, (n, u) => n + u.xml.length) > _mostUndo) {
        _undo.removeAt(0);
      }
      _selected = result.note;
      _shown = _lyric = null;
      _layout = null;
    });
  }

  Note? get _selectedNote =>
      _selected == null ? null : _score?.note(_selected ?? -1);

  void _move(int semitones) => _edit((score, note) {
    final midi = note.midi;
    if (note.isRest) {
      return score.restToNote(note.id, const Pitch('B', 4));
    }
    if (midi == null) return const EditResult(EditError.notPitched, null);
    return score.setPitch(
      note.id,
      Pitch.fromMidi(midi + semitones, flats: semitones < 0),
    );
  });

  void _addThird() => _edit((score, note) {
    final midi = note.midi;
    if (midi == null) return const EditResult(EditError.notPitched, null);
    return score.addToChord(note.id, Pitch.fromMidi(midi + 4));
  });

  void _delete() => _edit((score, note) => score.deleteNote(note.id));

  void _undoLast() {
    if (_undo.isEmpty) return;
    setState(() {
      final last = _undo.removeLast();
      _score = Score.parse(last.xml);
      _shown = _lyric = null;
      _layout = null;
      _selected = last.selected;
      _dropHidden();
    });
  }

  /// A part may be hidden with the selected note in it.
  void _dropHidden() {
    final part = _selectedNote?.part;
    if (part == null || !_parts[part]) _selected = null;
  }

  /// The note before or after, in the order of the file.
  void _step(int by) {
    final score = _score;
    if (score == null) return;
    var id = (_selected ?? -1) + by;
    final layout = _layout;
    // There is no layout yet just after an edit.
    bool shown(int id) =>
        _parts[score.note(id)?.part ?? 0] &&
        (layout == null || layout.boxOf(id) != null);
    while (id >= 0 && id < score.noteCount && !shown(id)) {
      id += by;
    }
    if (id < 0 || id >= score.noteCount) return;
    setState(() => _selected = id);
    final box = layout?.boxOf(id)?.box;
    // With the lines above and below it.
    if (box != null) _view.revealRect(box.inflate(3));
  }

  KeyEventResult _onKey(FocusNode node, KeyEvent event) {
    if (event is KeyUpEvent) return KeyEventResult.ignored;
    final keys = HardwareKeyboard.instance;
    final by = keys.isShiftPressed ? 12 : 1;
    switch (event.logicalKey) {
      case LogicalKeyboardKey.pageDown || LogicalKeyboardKey.space:
        _view.turnScreen(1);
      case LogicalKeyboardKey.pageUp:
        _view.turnScreen(-1);
      case LogicalKeyboardKey.arrowUp:
        _move(by);
      case LogicalKeyboardKey.arrowDown:
        _move(-by);
      case LogicalKeyboardKey.arrowLeft:
        _step(-1);
      case LogicalKeyboardKey.arrowRight:
        _step(1);
      case LogicalKeyboardKey.delete || LogicalKeyboardKey.backspace:
        _delete();
      case LogicalKeyboardKey.keyZ
          when keys.isControlPressed || keys.isMetaPressed:
        _undoLast();
      default:
        return KeyEventResult.ignored;
    }
    return KeyEventResult.handled;
  }

  // ---- Widgets -------------------------------------------------------------

  bool get _canShrink => _space > 3;
  bool get _canGrow => _space < 39;

  /// Without room for all buttons beside the name.
  bool get _isNarrow => MediaQuery.sizeOf(context).width < 600;

  @override
  Widget build(BuildContext context) => Scaffold(
    // Pages lie on something darker than they are.
    backgroundColor: _arrangement == Arrangement.pages
        ? null
        : _texts.theme.paper,
    appBar: AppBar(
      title: Text(_name),
      actions: [
        IconButton(
          tooltip: 'Open a file',
          onPressed: _pick,
          icon: const Icon(Icons.folder_open),
        ),
        PopupMenuButton<String>(
          tooltip: 'Samples',
          icon: const Icon(Icons.library_music_outlined),
          onSelected: _openSample,
          itemBuilder: (context) => [
            for (final s in samples) PopupMenuItem(value: s, child: Text(s)),
          ],
        ),
        if (_parts.length > 1)
          PopupMenuButton<int>(
            tooltip: 'Parts',
            icon: const Icon(Icons.groups_outlined),
            onSelected: _togglePart,
            itemBuilder: (context) => [
              for (var i = 0; i < _parts.length; i++)
                CheckedPopupMenuItem(
                  value: i,
                  checked: _parts[i],
                  child: Text(_score?.partNames[i] ?? ''),
                ),
            ],
          ),
        PopupMenuButton<VoidCallback>(
          tooltip: 'Show',
          icon: const Icon(Icons.tune),
          onSelected: (change) => setState(() {
            change();
            _shown = null;
            _layout = null;
          }),
          itemBuilder: (context) => [
            PopupMenuItem(
              value: () => _semitones++,
              child: Text('A semitone up (now $_semitones)'),
            ),
            PopupMenuItem(
              value: () => _semitones--,
              child: const Text('A semitone down'),
            ),
            CheckedPopupMenuItem(
              value: () => _concertPitch = !_concertPitch,
              checked: _concertPitch,
              child: const Text('Concert pitch'),
            ),
            CheckedPopupMenuItem(
              value: () => _solfege = !_solfege,
              checked: _solfege,
              child: const Text('Solfège'),
            ),
            CheckedPopupMenuItem(
              value: () => _lyricScale = _lyricScale == 1 ? 1.5 : 1,
              checked: _lyricScale != 1,
              child: const Text('Large lyrics'),
            ),
          ],
        ),
        IconButton(
          tooltip: _playing ? 'Stop' : 'Move the cursor',
          onPressed: _score == null ? null : _togglePlaying,
          icon: Icon(_playing ? Icons.stop : Icons.play_arrow),
        ),
        PopupMenuButton<VoidCallback>(
          tooltip: 'View',
          icon: Icon(_arrangement.icon),
          onSelected: setState,
          itemBuilder: (context) => [
            for (final a in Arrangement.values)
              CheckedPopupMenuItem(
                value: () {
                  _arrangement = a;
                  _layout = null;
                },
                checked: a == _arrangement,
                child: Text(a.label),
              ),
            const PopupMenuDivider(),
            for (final f in Following.values)
              CheckedPopupMenuItem(
                value: () => _following = f,
                checked: f == _following,
                enabled: _arrangement == Arrangement.row,
                child: Text(f.label),
              ),
            const PopupMenuDivider(),
            CheckedPopupMenuItem(
              value: () {
                final from = _selectedNote?.measure ?? 0;
                final count = _score?.measureCount ?? 0;
                _loop = _loop == null
                    ? (first: from, end: min(from + 4, count))
                    : null;
              },
              checked: _loop != null,
              child: const Text('Loop four measures'),
            ),
            PopupMenuItem(value: _fitHeight, child: const Text('Fit height')),
            if (_isNarrow) ...[
              PopupMenuItem(
                enabled: _canShrink,
                value: () => _zoom(-1),
                child: const Text('Smaller'),
              ),
              PopupMenuItem(
                enabled: _canGrow,
                value: () => _zoom(1),
                child: const Text('Larger'),
              ),
            ],
          ],
        ),
        if (!_isNarrow) ...[
          IconButton(
            tooltip: 'Smaller',
            onPressed: _canShrink ? () => _zoom(-1) : null,
            icon: const Icon(Icons.zoom_out),
          ),
          IconButton(
            tooltip: 'Larger',
            onPressed: _canGrow ? () => _zoom(1) : null,
            icon: const Icon(Icons.zoom_in),
          ),
        ],
      ],
    ),
    body: Focus(
      focusNode: _focus,
      autofocus: true,
      onKeyEvent: _onKey,
      child: LayoutBuilder(builder: _body),
    ),
    bottomNavigationBar: _EditBar(
      note: _selectedNote,
      status: ValueListenableBuilder(
        valueListenable: _layoutTime,
        builder: (context, time, _) => Text(_status(time)),
      ),
      onUp: () => _move(1),
      onDown: () => _move(-1),
      onAddThird: _addThird,
      onDelete: _delete,
      onUndo: _undo.isEmpty ? null : _undoLast,
    ),
  );

  void _zoom(int by) => setState(() => _space += by);

  void _fitHeight() {
    final layout = _layout;
    if (layout == null) return;
    _space = ScoreView.fitHeight(
      layout,
      _viewSize.height,
      padding: _padding,
    ).clamp(2, 40);
  }

  void _togglePart(int part) => setState(() {
    final parts = [..._parts]..[part] = !_parts[part];
    if (!parts.contains(true)) return;
    _parts = parts;
    _layout = null;
    _dropHidden();
  });

  Widget _body(BuildContext context, BoxConstraints size) {
    final score = _score;
    if (score == null) return const SizedBox();
    _viewSize = size.biggest;
    final layout = _layoutFor(
      score,
      _arrangement == Arrangement.column
          ? (size.maxWidth - _padding.horizontal) / _space
          : 0,
    );
    final colors = Theme.of(context).colorScheme;
    final own = _own, loop = _loop, lyric = _lyric;
    return ScoreView(
      layout: layout,
      texts: _texts,
      space: _space,
      padding: _padding,
      controller: _view,
      cursor: _cursor,
      cursorShape: _arrangement == Arrangement.pages
          ? ScoreCursorShape.measure
          : ScoreCursorShape.line,
      follow: _playing ? _following.follow : ScoreFollow.none,
      lineAt: _following.lineAt,
      selected: {?_selected},
      layers: [
        if (own != null)
          BandsLayer(layout.partBands(own), colors.primary.withAlpha(24)),
        if (loop != null)
          BandsLayer(
            layout.bandsOf(
              (measure: loop.first, at: 0),
              (measure: loop.end - 1, at: double.infinity),
            ),
            colors.tertiary.withAlpha(40),
          ),
        if (lyric != null)
          BandsLayer([
            for (final l in layout.lyrics)
              if ((l.note, l.lyric) == lyric) l.box.inflate(0.3),
          ], colors.secondary.withAlpha(60)),
      ],
      onZoom: (space) => setState(() => _space = space.clamp(2, 40)),
      onTap: (point) => _onTap(layout, point),
      onLongPress: (point) {
        final time = layout.timeAt(point);
        if (time == null) return;
        _cursor.value = ScoreCursor(time);
        _view.reveal(time);
      },
    );
  }

  static const _padding = EdgeInsets.all(12);

  void _onTap(ScoreLayout layout, Offset point) {
    _focus.requestFocus();
    setState(() {
      _lyric = null;
      final part = layout.staffHeadAt(point);
      if (part != null) {
        _own = part == _own ? null : part;
        return;
      }
      _selected = layout.noteAt(point);
      if (_selected != null) return;
      for (final l in layout.lyrics) {
        if (l.box.inflate(0.5).contains(point)) _lyric = (l.note, l.lyric);
      }
    });
  }

  String _status(Duration layout) =>
      '${_score?.noteCount ?? 0} notes\n'
      'Read ${_readTime.inMilliseconds} ms, '
      'layout ${layout.inMilliseconds} ms';
}

class _EditBar extends StatelessWidget {
  const _EditBar({
    required this.note,
    required this.status,
    required this.onUp,
    required this.onDown,
    required this.onAddThird,
    required this.onDelete,
    required this.onUndo,
  });

  final Note? note;
  final Widget status;
  final VoidCallback onUp, onDown, onAddThird, onDelete;
  final VoidCallback? onUndo;

  @override
  Widget build(BuildContext context) {
    final n = note;
    VoidCallback? when(bool possible, VoidCallback action) =>
        n != null && possible ? action : null;
    final isNote = n != null && !n.isRest;
    return BottomAppBar(
      child: Row(
        children: [
          IconButton(
            tooltip: 'Up a semitone',
            onPressed: when(true, onUp),
            icon: const Icon(Icons.arrow_upward),
          ),
          IconButton(
            tooltip: 'Down a semitone',
            onPressed: when(true, onDown),
            icon: const Icon(Icons.arrow_downward),
          ),
          IconButton(
            tooltip: 'Add a third above',
            onPressed: when(isNote, onAddThird),
            icon: const Icon(Icons.playlist_add),
          ),
          IconButton(
            tooltip: 'Delete',
            onPressed: when(isNote, onDelete),
            icon: const Icon(Icons.delete_outline),
          ),
          IconButton(
            tooltip: 'Undo',
            onPressed: onUndo,
            icon: const Icon(Icons.undo),
          ),
          const SizedBox(width: 8),
          Expanded(
            child: DefaultTextStyle.merge(
              style: Theme.of(context).textTheme.bodySmall,
              child: n == null
                  ? status
                  : Text(
                      '${n.pitch ?? (n.isRest ? 'Rest' : 'Unpitched')}, '
                      'measure ${n.measure + 1}',
                    ),
            ),
          ),
        ],
      ),
    );
  }
}
