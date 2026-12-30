import 'dart:async';
import 'dart:math';

import 'package:flutter/foundation.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter/widgets.dart';

import 'layout.dart';
import 'painter.dart';
import 'places.dart';
import 'score.dart';

/// How a view goes with its cursor.
enum ScoreFollow {
  none,

  /// Turns to what comes next when the cursor nears the end of what is seen.
  turns,

  /// Lets an endless score flow past a line that stands still, but for at its
  /// ends. A score on systems it turns.
  line,
}

/// Moves a [ScoreView], and tells where things are in it. Tells its listeners
/// when they have moved.
class ScoreViewController extends ChangeNotifier {
  _ScoreViewState? _view;

  /// Brings a time into sight where it is not. With a line to follow, to that.
  void reveal(ScoreTime time, {bool animate = true}) =>
      _view?._reveal(time, animate: animate);

  /// Brings what is at [rect] in the layout into sight, moving no further than
  /// that takes; the start of it when there is not room for all. [covered] is
  /// how much of the view something lies over, such as a keyboard. It goes no
  /// further than the ends of the score: for more room there, give it more
  /// [ScoreView.padding].
  ///
  /// It is of the layout that is shown: for a new one, call this after a frame.
  void revealRect(
    Rect rect, {
    EdgeInsets covered = EdgeInsets.zero,
    bool animate = true,
  }) => _view?._revealRect(rect, covered, animate: animate);

  /// Goes one screen on, or back when [by] is negative: no further than to
  /// where the measure, the system or the page begins that is cut off there.
  void turnScreen(int by) => _view?._turnScreen(by);

  /// Where a point of the layout is in the view. Null without a view.
  Offset? toView(Offset point) => _view?._toView(point);

  /// The point of the layout at one in the view.
  Offset? toScore(Offset point) => _view?._toScore(point);

  void _moved() => notifyListeners();
}

/// A scrolling view of a layout: down its systems or its pages, or along the
/// only one when it is endless. It also scrolls the other way when there is
/// more than fits.
///
/// Only what is in sight is drawn. When the layout or the size of things
/// changes, the music in the middle stays there: so a layout may be disposed of
/// only once the view has shown another for a frame.
class ScoreView extends StatefulWidget {
  const ScoreView({
    required this.layout,
    required this.texts,
    required this.space,
    this.selected = const {},
    this.colors,
    this.fingerScrolls = true,
    this.onTap,
    this.onLongPress,
    this.cursor,
    this.cursorShape = ScoreCursorShape.line,
    this.cursorColor,
    this.follow = ScoreFollow.turns,
    this.isPlaying = true,
    this.lineAt = 0.5,
    this.holdSigns = true,
    this.layers = const [],
    this.onZoom,
    this.leastSpace = 0,
    this.mostSpace = double.infinity,
    this.controller,
    this.padding = EdgeInsets.zero,
    this.pageGap = 12,
    super.key,
  });

  final ScoreLayout layout;
  final ScoreTexts texts;

  /// Pixels to a staff space.
  final double space;

  final Set<int> selected;

  /// Notes in colours of their own, drawn over those of the score. They may
  /// change with each frame, as the score itself is not painted again. One that
  /// is not opaque lets the score's own colour through, so that it can fade.
  final ValueListenable<Map<int, Color>>? colors;

  /// Whether one finger scrolls, or a pen. Without it, for a host that draws
  /// with them, a wheel and a trackpad still do, and two fingers when there is
  /// [onZoom].
  final bool fingerScrolls;

  /// With the point of the layout, which may lie outside it: see
  /// [ScoreLayout.noteAt], [ScorePlaces.staffHeadAt] and [ScoreLayout.timeAt].
  /// A touch that stops a fling is no tap, nor is a long one.
  final ValueChanged<Offset>? onTap, onLongPress;

  /// Marks a time, and may change with each frame: the score itself is not
  /// painted again. With null in it there is no mark.
  final ValueListenable<ScoreCursor?>? cursor;
  final ScoreCursorShape cursorShape;

  /// Otherwise that of the theme of [texts].
  final Color? cursorColor;

  /// Whether and how to scroll with [cursor], but while the user does. When
  /// this changes from none, the view goes to it if [isPlaying]; a turn on its
  /// way stops when it becomes none.
  final ScoreFollow follow;

  /// Whether [cursor] moves by itself. While it does not, the view stays where
  /// it is, but for what [ScoreViewController] does.
  final bool isPlaying;

  /// Where the line stands of [ScoreFollow.line], from 0 at the left edge to 1.
  final double lineAt;

  /// Whether the clef and key stay at the left edge of an endless score.
  final bool holdSigns;

  /// What else is drawn, from the bottom to the top.
  final List<ScoreLayer> layers;

  /// Called at the end of a pinch with the [space] it asks for. To take it on
  /// is up to the host. Without this there is no zooming.
  final ValueChanged<double>? onZoom;

  /// No pinch goes further than to these. A [space] beyond them stays.
  final double leastSpace, mostSpace;

  final ScoreViewController? controller;
  final EdgeInsets padding;

  /// Pixels between pages.
  final double pageGap;

  /// The [space] at which the whole height of a layout fits into a view. Always
  /// more than nothing, also without a score or a view to speak of.
  static double fitHeight(
    ScoreLayout layout,
    double height, {
    EdgeInsets padding = EdgeInsets.zero,
  }) => max(height - padding.vertical, 1) / max(layout.height, 4);

  @override
  State<ScoreView> createState() => _ScoreViewState();
}

/// A layout in a view: which piece is where. The offsets here are pixels from
/// the start of what scrolls, with its padding.
class _Frame {
  /// In a view of [outer], magnified by [zoom].
  _Frame(ScoreView view, this.outer, {this.zoom = 1})
    : size = outer / zoom,
      layout = view.layout,
      space = view.space,
      padding = view.padding,
      gap = view.layout.pageCount > 0 ? view.pageGap : 0;

  final ScoreLayout layout;
  final double space;
  final EdgeInsets padding;
  final double gap;
  final double zoom;
  final Size outer, size;

  // An endless system is drawn in pieces this wide.
  static const _tile = 60.0;

  // Room for what stands over the end of the last bar line.
  static const _end = 1.0;

  bool get endless => layout.endless;
  Axis get axis => endless ? Axis.horizontal : Axis.vertical;

  int get count => endless
      ? (layout.width / _tile).ceil()
      : layout.pageCount > 0
      ? layout.pageCount
      : layout.systemCount;

  Rect regionOf(int i) => endless
      ? Rect.fromLTRB(
          i * _tile,
          0,
          i + 1 < count ? (i + 1) * _tile : layout.width + _end,
          layout.height,
        )
      : layout.pageCount > 0
      ? layout.pageRect(i)
      : layout.systemRegion(i);

  /// Where the layers of a piece are drawn. They may reach over the edge of the
  /// layout, to wherever the view may end while it is pinched, but not over that
  /// of a page.
  Rect layersOf(int i) {
    final region = regionOf(i);
    if (layout.pageCount > 0) return region;
    final reach = outer.longestSide / _ScoreViewState._leastZoom / space;
    final isFirst = i == 0, isLast = i + 1 == count;
    return Rect.fromLTRB(
      region.left - (!endless || isFirst ? reach : 0),
      region.top - (endless || isFirst ? reach : 0),
      region.right + (!endless || isLast ? reach : 0),
      region.bottom + (endless || isLast ? reach : 0),
    );
  }

  List<double>? _extents;

  /// How long each piece is, along the way the score goes. The list asks for
  /// all of them, over and over.
  List<double> get extents => _extents ??= [
    for (var i = 0; i < count; i++)
      (endless ? regionOf(i).width : regionOf(i).height) * space +
          (i + 1 < count ? gap : 0),
  ];

  /// What all of it takes, with the padding.
  Size get whole => Size(
    (layout.width + (endless ? _end : 0)) * space + padding.horizontal,
    layout.height * space +
        max(layout.pageCount - 1, 0) * gap +
        padding.vertical,
  );

  double get mostX => max(whole.width - size.width, 0);
  double get mostY => max(whole.height - size.height, 0);

  Offset within(Offset scroll) =>
      Offset(scroll.dx.clamp(0, mostX), scroll.dy.clamp(0, mostY));

  /// What is narrower than the view stands in its middle, but for the start of
  /// an endless score.
  Offset get origin => Offset(
    padding.left + (endless ? 0 : max((size.width - whole.width) / 2, 0)),
    padding.top,
  );

  Offset toContent(Offset point) =>
      origin +
      point * space +
      Offset(0, gap == 0 ? 0 : gap * layout.pageAt(point.dy));

  Offset toScore(Offset content) {
    final at = content - origin;
    if (gap == 0) return at / space;
    final step = layout.pageRect(0).height * space + gap;
    final above = (at.dy / step).floor().clamp(0, layout.pageCount - 1);
    return Offset(at.dx, at.dy - above * gap) / space;
  }

  bool isLike(_Frame other) =>
      other.layout == layout &&
      other.space == space &&
      other.padding == padding &&
      other.gap == gap &&
      other.size == size;
}

class _ScoreViewState extends State<ScoreView>
    with SingleTickerProviderStateMixin {
  // How long the view stays where a mouse wheel took it.
  static const _rest = Duration(seconds: 1);
  static const _turning = Duration(milliseconds: 250);

  // Left of a measure that the view turns to.
  static const _before = 1.0;

  /// Along the way the score goes, and the other way.
  var _along = _controllerAt(0), _across = _controllerAt(0);
  bool _dragged = false;
  Timer? _wheeled;

  /// The way a finger drags, which the scroll view of that way sees to.
  Axis? _dragAxis;

  /// Whether it has begun since the finger came down.
  bool _hasDragged = false;

  /// How far a dragging finger has gone, and whether far enough the other way
  /// to take the view along there too.
  Offset _gone = Offset.zero;
  bool _isFree = false;
  VelocityTracker? _speed;

  /// The way that goes on by itself after a drag of the other.
  Axis? _glide;

  /// While the view goes on after a drag, and shortly after.
  Timer? _coasting;
  static const _settling = Duration(milliseconds: 150);

  /// Whether what the fingers do can be a tap, and since when.
  bool _canTap = false;
  Duration _downAt = Duration.zero;

  /// The measure last scrolled to. Who has scrolled away is brought back with
  /// the next one.
  int? _followed;

  /// Whether the user has scrolled since then.
  bool _isAway = false;

  /// Where the view turns to, along and across, while it does.
  double? _alongTo, _acrossTo;
  int _turns = 0;

  /// Whether that is after the cursor, and not the host's wish.
  bool _follows = false;

  /// Whether a finger has stopped such a turn, and not to scroll so far.
  bool _isCutOff = false;

  /// Moves the view across. The scroll view itself would keep the fingers from
  /// the one in it for as long.
  AnimationController? _slide;
  bool _sliding = false;

  _Frame? _frame;

  // A pinch: the pointers on the view, how far apart they were, and what it
  // comes to so far.
  final _pointers = <int, Offset>{};

  /// Whether there has been more than one since the first of them. Then none is
  /// a tap.
  bool _several = false;
  double? _span;
  double _zoom = 1;

  /// What the next frame is to have at a point of the view, in place of what is
  /// in the middle: with a pinch, what it is around.
  ({Offset score, Offset view})? _held;

  ScoreLayout get layout => widget.layout;
  bool get _pinching => _span != null;

  @override
  void initState() {
    super.initState();
    final slide = AnimationController.unbounded(
      vsync: this,
      animationBehavior: AnimationBehavior.normal,
    );
    slide
      ..addListener(() => _slideAt(slide.value))
      ..addStatusListener((status) {
        if (status.isCompleted) _acrossTo = null;
      });
    _slide = slide;
    widget.cursor?.addListener(_followCursor);
    widget.controller?._view = this;
    _across.addListener(_tellMoved);
    _along.addListener(_tellMoved);
    _goToCursor();
    void rebuild() => setState(() {});
    _lifecycle = AppLifecycleListener(onShow: rebuild, onResume: rebuild);
  }

  AppLifecycleListener? _lifecycle;

  /// See [ScorePainter.pixelRatio]. Not out of sight, where iOS makes no image,
  /// and would leave the one that is kept empty.
  double? get _pixelRatio => switch (WidgetsBinding.instance.lifecycleState) {
    null ||
    AppLifecycleState.resumed ||
    AppLifecycleState.inactive => MediaQuery.maybeDevicePixelRatioOf(context),
    _ => null,
  };

  @override
  void didUpdateWidget(ScoreView old) {
    super.didUpdateWidget(old);
    if (old.controller != widget.controller) {
      if (old.controller?._view == this) old.controller?._view = null;
      widget.controller?._view = this;
      _tellLater();
    }
    if (old.cursor != widget.cursor) {
      old.cursor?.removeListener(_followCursor);
      widget.cursor?.addListener(_followCursor);
    }
    if (old.layout.endless != layout.endless) {
      _dragged = false;
      _glide = null;
      _wheeled?.cancel();
      _wheeled = null;
    }
    if (_follows &&
        old.follow != widget.follow &&
        widget.follow == ScoreFollow.none) {
      _stopTurn();
    }
    if (old.layout != layout ||
        old.space != widget.space ||
        old.cursor != widget.cursor ||
        old.follow != widget.follow ||
        old.isPlaying != widget.isPlaying ||
        old.lineAt != widget.lineAt) {
      _goToCursor();
    }
  }

  @override
  void dispose() {
    _lifecycle?.dispose();
    widget.cursor?.removeListener(_followCursor);
    if (widget.controller?._view == this) widget.controller?._view = null;
    _wheeled?.cancel();
    _coasting?.cancel();
    _slide?.dispose();
    _across.dispose();
    _along.dispose();
    super.dispose();
  }

  void _tellMoved() => widget.controller?._moved();

  /// Not while widgets are built.
  void _tellLater() => WidgetsBinding.instance.addPostFrameCallback((_) {
    if (mounted) _tellMoved();
  });

  // ---- Where things are ----------------------------------------------------

  Offset get _scroll => _at(
    _along.hasClients ? _along.offset : 0,
    _across.hasClients ? _across.offset : 0,
  );

  bool get _isTurning => _alongTo != null || _acrossTo != null;

  /// Where the view is, once a turn on its way has arrived.
  Offset get _aim {
    final scroll = _scroll;
    final (along, across) = _frame?.endless ?? true
        ? (scroll.dx, scroll.dy)
        : (scroll.dy, scroll.dx);
    return _at(_alongTo ?? along, _acrossTo ?? across);
  }

  Offset _at(double along, double across) =>
      _frame?.endless ?? true ? Offset(along, across) : Offset(across, along);

  Offset? _toView(Offset point) {
    final frame = _frame;
    if (frame == null) return null;
    return (frame.toContent(point) - _scroll) * frame.zoom;
  }

  Offset? _toScore(Offset point) {
    final frame = _frame;
    return frame?.toScore(point / frame.zoom + _scroll);
  }

  /// How wide what is held at the left edge is, with a point of the layout
  /// there.
  double _heldWidth(double left) =>
      widget.holdSigns ? HeldPainter.heldAt(layout, left).width : 0;

  /// Makes a new frame show what the last one did.
  void _enter(_Frame frame) {
    final last = _frame, held = _held;
    _held = null;
    if (last == null || last.isLike(frame)) {
      _frame = frame;
      if (last == null) _tellLater();
      return;
    }
    _followed = null;
    _put(
      frame,
      held == null
          ? _kept(last, frame)
          : _carried(last, frame, held.score, held.view),
    );
  }

  /// Without telling the scroll views, which are laid out only after this.
  void _put(_Frame frame, Offset scroll) {
    final last = _frame;
    _frame = frame;
    final at = frame.within(scroll);
    final (along, across) = frame.endless ? (at.dx, at.dy) : (at.dy, at.dx);
    if (last != null && last.axis != frame.axis) {
      _replaceControllers(along, across);
    } else {
      if (_along.hasClients) _along.position.correctPixels(along);
      if (_across.hasClients) _across.position.correctPixels(across);
    }
    _tellLater();
    _stopTurn();
  }

  void _stopTurn() {
    _stopSlide();
    if (_alongTo == null) return;
    // A turn on its way would go on to where it was to end before. To stop it
    // tells those who listen, so that waits, but not for its next step.
    _alongTo = null;
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted && _alongTo == null) _stop();
    });
  }

  /// What a host has stored of the scroll views would be taken for the other's.
  static ScrollController _controllerAt(double offset) =>
      ScrollController(initialScrollOffset: offset, keepScrollOffset: false);

  /// For the scroll views the other way round, which are others: a finger may
  /// still have hold of those there were.
  void _replaceControllers(double along, double across) {
    final old = [_along, _across];
    _along = _controllerAt(along)..addListener(_tellMoved);
    _across = _controllerAt(across)..addListener(_tellMoved);
    // They are in use until this frame is done.
    WidgetsBinding.instance.addPostFrameCallback((_) {
      for (final controller in old) {
        controller.dispose();
      }
    });
  }

  void _stopSlide() {
    _slide?.stop();
    _acrossTo = null;
  }

  void _stop() {
    if (_along.hasClients) _along.jumpTo(_along.offset);
  }

  Offset _kept(_Frame last, _Frame frame) {
    final scroll = _aim;
    // Who is at the start or the end stays there.
    final at = last.endless ? scroll.dx : scroll.dy;
    final most = last.endless ? last.mostX : last.mostY;
    final whole = at < 1
        ? 0.0
        : at > most - 1
        ? double.infinity
        : null;
    if (whole == 0 && last.endless != frame.endless) return Offset.zero;
    final to = _carried(
      last,
      frame,
      last.toScore(scroll + last.size.center(Offset.zero)),
      frame.size.center(Offset.zero),
    );
    // So does who sees the top of an endless score.
    return frame.endless
        ? Offset(whole ?? to.dx, last.endless && scroll.dy < 1 ? 0 : to.dy)
        : Offset(to.dx, whole ?? to.dy);
  }

  /// The scroll offset of [frame] that has at a point of the view what was at a
  /// point of the last one's layout.
  static Offset _carried(
    _Frame last,
    _Frame frame,
    Offset score,
    Offset view,
  ) => frame.toContent(_sameIn(last, frame, score)) - view;

  /// The point of [frame]'s layout with what is at one of the last one's.
  static Offset _sameIn(_Frame last, _Frame frame, Offset score) {
    if (last.layout == frame.layout) return score;
    final anchor = last.layout.anchorAt(score);
    if (anchor == null) return score;
    return frame.layout.offsetOf(anchor) ??
        // Of a part that is hidden now.
        frame.layout.measureBox(anchor.measure)?.box.center ??
        score;
  }

  // ---- Following -----------------------------------------------------------

  /// Without a movement, once what has changed is laid out.
  void _goToCursor() {
    _followed = null;
    WidgetsBinding.instance.addPostFrameCallback((_) {
      if (mounted) _followCursor(jump: true);
    });
  }

  void _followCursor({bool jump = false}) {
    final cursor = widget.cursor?.value;
    if (cursor == null) _followed = null;
    if (cursor == null ||
        widget.follow == ScoreFollow.none ||
        !widget.isPlaying ||
        _dragged ||
        _glide != null ||
        _pinching ||
        _wheeled != null) {
      return;
    }
    _show(cursor.time, x: cursor.x, playing: true, animate: !jump);
  }

  void _reveal(ScoreTime time, {required bool animate}) {
    // Also where a turn after the cursor is on its way there already.
    _follows = false;
    _followed = null;
    _show(time, playing: false, animate: animate);
  }

  void _revealRect(Rect rect, EdgeInsets covered, {required bool animate}) {
    final frame = _frame;
    if (frame == null) return;
    _follows = false;
    final padding = frame.padding, size = frame.size;
    final left = max(padding.left, covered.left);
    final right = size.width - max(padding.right, covered.right);
    final from = _aim;
    final start = frame.toContent(rect.topLeft);
    final end = frame.toContent(rect.bottomRight);
    var x = _nearest(from.dx, start.dx, end.dx, left, right);
    if (frame.endless) {
      // Nor under the signs that are held there.
      final clear = _clearAt(frame, rect.left);
      final held = _heldWidth(frame.toScore(Offset(x, 0)).dx) * frame.space;
      if (start.dx < x + held) x = min(clear, start.dx - left);
    }
    final to = frame.within(
      Offset(
        x,
        _nearest(
          from.dy,
          start.dy,
          end.dy,
          max(padding.top, covered.top),
          size.height - max(padding.bottom, covered.bottom),
        ),
      ),
    );
    if ((to - from).distance < 1) return;
    // The host's wish is as good as the user's.
    _isAway = true;
    final (along, across) = frame.endless ? (to.dx, to.dy) : (to.dy, to.dx);
    _scrollTo(along, across: across, animate: animate);
  }

  /// The scroll offset nearest to [from] with [start] to [end] between two
  /// places of the view: from [start] when that is not room enough.
  static double _nearest(
    double from,
    double start,
    double end,
    double low,
    double high,
  ) {
    final first = start - low, last = end - high;
    if (last >= first) return from >= first && from <= last ? from : first;
    return from.clamp(last, first);
  }

  void _show(
    ScoreTime time, {
    required bool playing,
    required bool animate,
    double? x,
  }) {
    final frame = _frame;
    final place = layout.placeOf(time);
    if (frame == null || place == null) return;
    if (!frame.endless) {
      final isNew = !playing || time.measure != _followed;
      if (playing) _followed = time.measure;
      if (isNew) _isAway = false;
      final down = isNew
          ? _turnDown(frame, place.system, playing: playing)
          : null;
      final over = _turnOver(frame, time.measure, place.x, isNew: isNew);
      if (down != null || over != null) {
        _scrollTo(
          down ?? _aim.dy,
          across: over,
          animate: animate,
          follows: playing,
        );
      }
      return;
    }
    final at = x ?? place.x;
    if (widget.follow == ScoreFollow.line) {
      _scrollTo(
        frame.toContent(Offset(at, 0)).dx - frame.size.width * widget.lineAt,
        // Playing moves it by itself.
        animate: animate && !playing,
        follows: playing,
      );
      return;
    }
    final to = _turnAcross(frame, at, playing: playing);
    if (to != null) _scrollTo(to, animate: animate, follows: playing);
  }

  /// Where to go for a place along an endless score that is about to be out of
  /// sight, or is. Null when it is in it, and with [playing] well in it.
  double? _turnAcross(_Frame frame, double x, {required bool playing}) {
    final from = _aim.dx;
    final at = frame.toContent(Offset(x, 0)).dx - from;
    final left = _heldWidth(frame.toScore(Offset(from, 0)).dx) * frame.space;
    final size = frame.size;
    // In a low view the music is large for its width, and less of it is seen
    // ahead.
    final margin = playing
        ? size.width * (size.width > size.height ? 0.2 : 0.1)
        // No more than a note head.
        : 1.5 * frame.space;
    if (at >= left && at <= size.width - margin) return null;
    // All the way back when that will do, to the clefs and names.
    final to = at + from <= size.width - margin
        ? 0.0
        : _landAcross(frame, x).clamp(0.0, frame.mostX);
    return (to - from).abs() < 1 ? null : to;
  }

  /// The scroll offset with a place just right of what is held there.
  double _landAcross(_Frame frame, double x) => _clearAt(frame, x - _before);

  /// The scroll offset with a place at the end of what is held there. That
  /// depends on where the left edge comes to be, so it is found step by step.
  double _clearAt(_Frame frame, double x) {
    var width = 0.0;
    while (true) {
      final held = _heldWidth(x - width);
      if (held <= width) return frame.toContent(Offset(x - width, 0)).dx;
      width = held;
    }
  }

  /// Where to go across a page wider than the view for a measure of it, or for
  /// the place at [x] in one that is wider itself. Null when it is in sight, or
  /// was already shown when the measure was new.
  double? _turnOver(
    _Frame frame,
    int measure,
    double x, {
    required bool isNew,
  }) {
    final box = layout.measureBox(measure)?.box;
    if (frame.mostX <= 0 || box == null) return null;
    final from = _aim.dx;
    final left = frame.padding.left;
    final width = max(frame.size.width - frame.padding.horizontal, 0.0);
    double at(double x) => frame.toContent(Offset(x, 0)).dx - left;
    var start = at(box.left), end = at(box.right);
    var before = min(_before * frame.space, width - (end - start));
    if (before < 0) {
      if (_isAway) return null;
      before = _before * frame.space;
      start = at(x);
      // Some of what comes next.
      end = start + width * 0.1;
    } else if (!isNew) {
      return null;
    }
    if (start >= from - 0.5 && end <= from + width + 0.5) return null;
    // All the way back when that will do, to the clefs and names.
    final to = end <= width ? 0.0 : min(start - before, frame.mostX);
    return (to - from).abs() < 1 ? null : to;
  }

  /// Where to go for a system. Null when it is in sight, and with [playing]
  /// also the next one.
  double? _turnDown(_Frame frame, int system, {required bool playing}) {
    final from = _aim.dy;
    // What no padding covers.
    final height = max(frame.size.height - frame.padding.vertical, 0.0);
    final low = from + frame.padding.top, high = low + height;
    ({double top, double bottom}) reachOf(int i) {
      final extent = layout.systemExtent(i);
      final top = frame.toContent(extent.topLeft).dy;
      return (top: top, bottom: top + extent.height * frame.space);
    }

    bool isSeen(int i) {
      final (:top, :bottom) = reachOf(i);
      return top >= low - 0.5 && bottom <= high + 0.5;
    }

    var early = false;
    final (:top, :bottom) = reachOf(system);
    if (bottom - top > height) {
      // It never is as a whole. Who has scrolled down to a staff of it reads
      // that, measure after measure.
      if (top <= low + 0.5 && bottom > low) return null;
    } else if (isSeen(system)) {
      if (!playing || system + 1 == layout.systemCount || isSeen(system + 1)) {
        return null;
      }
      early = true;
    }
    var to = _headOf(frame, system);
    final page = layout.pageOf(system);
    if (page != null && layout.pageRect(page).height * frame.space <= height) {
      final whole = _headOfPage(frame, page);
      if (!early || whole > from + 0.5) to = whole;
    }
    // Not with so much above it, as a title, that the system is cut off, or
    // when it always is, that it is mostly out of sight.
    final start = top - frame.padding.top;
    if (bottom - top <= height) {
      to = max(to, bottom - height - frame.padding.top);
    } else if (start - to > height / 2) {
      to = start;
    }
    to = to.clamp(0.0, frame.mostY);
    // Only on, when it could still wait.
    if (early && to <= from + 0.5) return null;
    return (to - from).abs() < 1 ? null : to;
  }

  /// The scroll offset with a system's part of the page at the top.
  double _headOf(_Frame frame, int system) {
    final page = layout.pageOf(system);
    return page != null && layout.systemsOf(page).first == system
        ? _headOfPage(frame, page)
        : frame.toContent(layout.systemRegion(system).topLeft).dy -
              frame.padding.top;
  }

  double _headOfPage(_Frame frame, int page) =>
      frame.toContent(layout.pageRect(page).topLeft).dy - frame.padding.top;

  void _turnScreen(int by) {
    final frame = _frame;
    if (frame == null || by == 0) return;
    final from = _aim;
    final view = frame.size;
    if (frame.endless) {
      double heldAt(double scroll) =>
          _heldWidth(frame.toScore(Offset(scroll, 0)).dx) * frame.space;
      final next = from.dx + view.width;
      _scrollTo(
        _stopNear(
          from.dx,
          by > 0
              ? _clearAt(frame, frame.toScore(Offset(next, 0)).dx)
              : from.dx + heldAt(from.dx) - view.width,
          by,
          [
            for (final m in layout.measuresOf(0))
              // Not one that is still to come, which may be where less is held.
              if (by < 0 ||
                  frame.toContent(Offset(m.x - _before, 0)).dx <= next)
                _landAcross(frame, m.x),
          ],
        ),
        animate: true,
      );
      return;
    }
    final height = max(view.height - frame.padding.vertical, 0.0);
    _scrollTo(
      _stopNear(from.dy, from.dy + by.sign * height, by, [
        if (layout.pageCount > 0)
          for (var i = 0; i < layout.pageCount; i++) _headOfPage(frame, i)
        else
          for (var i = 0; i < layout.systemCount; i++) _headOf(frame, i),
      ], reach: frame.gap),
      animate: true,
    );
  }

  /// The stop nearest to [raw] on the way there, or [raw] itself. So nothing is
  /// passed over, but for [reach]: there is nothing between two pages. All that
  /// is there shows from the start when that is on the way.
  static double _stopNear(
    double from,
    double raw,
    int by,
    List<double> stops, {
    double reach = 0,
  }) => by > 0
      ? stops.lastWhere(
          (s) => s <= raw + reach && s > from + 1,
          orElse: () => raw,
        )
      : raw <= 0
      ? 0
      : stops.firstWhere(
          (s) => s >= raw - reach && s < from - 1,
          orElse: () => raw,
        );

  /// To an offset along the way the score goes, and maybe one [across] it.
  void _scrollTo(
    double to, {
    required bool animate,
    double? across,
    bool follows = false,
  }) {
    final frame = _frame;
    // Fingers on it have it.
    if (frame == null || !_along.hasClients || _pinching) return;
    _stopGlide();
    _follows = follows;
    final goal = to.clamp(0.0, frame.endless ? frame.mostX : frame.mostY);
    final side = _across.hasClients ? across : null;
    final turn = ++_turns;
    if (!animate) {
      if (goal != _along.offset || _alongTo != null) _along.jumpTo(goal);
      // What was on its way across arrives.
      final arrived = side ?? _acrossTo;
      _alongTo = _acrossTo = null;
      if (arrived != null) _slide?.value = arrived;
      return;
    }
    // A turn across that is on its way goes on.
    if (side != null) {
      _slide?.value = _across.offset;
      _acrossTo = side;
      _slide?.animateTo(side, duration: _turning, curve: Curves.easeOut);
    }
    _alongTo = goal;
    unawaited(
      _along.animateTo(goal, duration: _turning, curve: Curves.easeOut)
      // Also when a finger stops it.
      .whenComplete(() {
        if (turn == _turns) _alongTo = null;
      }),
    );
  }

  void _slideAt(double offset) {
    if (!_across.hasClients) return;
    // What a drag has left of its own way ends here, and [_onScroll] is not
    // told.
    if (_dragAxis == _across.position.axis) _dragged = false;
    _sliding = true;
    _across.jumpTo(offset);
    _sliding = false;
  }

  bool _onScroll(ScrollNotification scroll) {
    // Not the user's.
    if (_sliding) return false;
    if (scroll is ScrollUpdateNotification && (_dragged || _glide != null)) {
      _coasting?.cancel();
      _coasting = Timer(_settling, () => _coasting = null);
    }
    if (scroll is ScrollStartNotification) {
      _dragged = scroll.dragDetails != null;
      if (_dragged) {
        _dragAxis = scroll.metrics.axis;
        _hasDragged = true;
        _isAway = true;
        _isCutOff = false;
        if (scroll.metrics.axis != _frame?.axis) _stopSlide();
      }
    } else if (scroll is ScrollEndNotification) {
      // Not when only the other way has come to its end.
      if (scroll.metrics.axis == _dragAxis) _dragged = false;
      if (scroll.metrics.axis == _glide) _glide = null;
    } else if (scroll is UserScrollNotification &&
        scroll.direction != ScrollDirection.idle &&
        !_dragged) {
      _isAway = true;
      if (scroll.metrics.axis != _frame?.axis) _stopSlide();
      _wheeled?.cancel();
      _wheeled = Timer(_rest, () => _wheeled = null);
    }
    return false;
  }

  // ---- Pinching ------------------------------------------------------------

  static const _leastZoom = 0.2, _mostZoom = 5.0;

  void _onDown(PointerDownEvent event) {
    if (_pointers.isEmpty) {
      _several = false;
      _canTap = _coasting == null;
      _stopGlide();
      _downAt = event.timeStamp;
      _hasDragged = false;
      _gone = Offset.zero;
      _isFree = false;
      _speed = VelocityTracker.withKind(event.kind);
    }
    if (event.kind == PointerDeviceKind.mouse) return;
    _pointers[event.pointer] = event.localPosition;
    if (_isTurning) _isCutOff = true;
    if (_pointers.length > 1) _several = true;
    if (_pointers.length == 2) _startPinch(_middle, _apart);
  }

  void _onMove(PointerMoveEvent event) {
    if (!_pointers.containsKey(event.pointer)) return;
    _pointers[event.pointer] = event.localPosition;
    final span = _span;
    if (span != null && _pointers.length == 2) _pinch(_middle, _apart / span);
    if (!_several) _dragAcross(event);
  }

  /// Takes the view along the way that the scroll view with the drag does not:
  /// a finger goes both ways, once it is clear that it means to.
  void _dragAcross(PointerMoveEvent event) {
    _speed?.addPosition(event.timeStamp, event.localPosition);
    _gone += event.localDelta;
    final position = _otherWay;
    if (position == null) return;
    final sideways = _dragAxis == Axis.horizontal;
    final main = (sideways ? _gone.dx : _gone.dy).abs();
    final other = (sideways ? _gone.dy : _gone.dx).abs();
    if (!_isFree) {
      _isFree = other > kPanSlop || (other > kTouchSlop && other > main / 2);
      if (_isFree) _stopSlide();
      return;
    }
    final by = sideways ? event.localDelta.dy : event.localDelta.dx;
    _sliding = true;
    position.jumpTo(
      (position.pixels - by).clamp(
        position.minScrollExtent,
        position.maxScrollExtent,
      ),
    );
    _sliding = false;
  }

  /// What scrolls the way that is not dragged, if there is anywhere to go.
  ScrollPosition? get _otherWay {
    final axis = _dragAxis, frame = _frame;
    if (axis == null || frame == null || !_hasDragged) return null;
    final controller = axis == frame.axis ? _across : _along;
    if (!controller.hasClients) return null;
    final position = controller.position;
    return position.maxScrollExtent > position.minScrollExtent
        ? position
        : null;
  }

  /// The way that was dragged goes on by itself.
  void _letGo() {
    final position = _otherWay;
    final speed = _speed?.getVelocity().pixelsPerSecond;
    if (!_isFree || speed == null) return;
    if (position is ScrollPositionWithSingleContext) {
      final by = _dragAxis == Axis.horizontal ? speed.dy : speed.dx;
      _sliding = true;
      position.goBallistic(
        by.abs() < kMinFlingVelocity
            ? 0
            : -by.clamp(-kMaxFlingVelocity, kMaxFlingVelocity),
      );
      _sliding = false;
      if (position.isScrollingNotifier.value) _glide = position.axis;
    }
  }

  /// The scroll view that a finger stops is the other.
  void _stopGlide() {
    final axis = _glide;
    if (axis == null) return;
    _glide = null;
    final controller = axis == _frame?.axis ? _along : _across;
    if (!controller.hasClients) return;
    _sliding = true;
    controller.jumpTo(controller.offset);
    _sliding = false;
  }

  void _onUp(PointerEvent event) {
    if (event.timeStamp - _downAt >= kLongPressTimeout) _canTap = false;
    if (event is PointerUpEvent && _pointers.length == 1 && !_several) _letGo();
    if (_pointers.remove(event.pointer) != null) {
      if (_pointers.length < 2) _endPinch();
      if (_pointers.length == 2) _goOnPinching();
    }
    if (_pointers.isEmpty && _isCutOff) {
      _isCutOff = false;
      // It goes on.
      _followed = null;
    }
  }

  Offset get _middle => _pointers.values.reduce((a, b) => a + b) / 2;
  double get _apart =>
      max((_pointers.values.first - _pointers.values.last).distance, 1);

  void _startPinch(Offset focus, double span) {
    final score = _toScore(focus);
    if (widget.onZoom == null || score == null) return;
    _stopSlide();
    setState(() {
      _held = (score: score, view: focus);
      _span = span;
      _dragged = false;
      _glide = null;
    });
  }

  /// With the two fingers left of more, from where they are.
  void _goOnPinching() {
    final score = _toScore(_middle);
    if (!_pinching || score == null) return;
    _held = (score: score, view: _middle);
    _span = _apart / _zoom;
  }

  void _pinch(Offset focus, double zoom) {
    final held = _held;
    if (!_pinching || held == null) return;
    setState(() {
      _held = (score: held.score, view: focus);
      _zoom = zoom.clamp(
        max(_leastZoom, min(widget.leastSpace / widget.space, 1)),
        min(_mostZoom, max(widget.mostSpace / widget.space, 1)),
      );
    });
  }

  void _endPinch() {
    if (!_pinching) return;
    final zoom = _zoom;
    setState(() {
      _span = null;
      _zoom = 1;
    });
    if (zoom != 1) widget.onZoom?.call(widget.space * zoom);
  }

  // ---- Widgets -------------------------------------------------------------

  @override
  Widget build(BuildContext context) => Listener(
    onPointerDown: _onDown,
    onPointerMove: _onMove,
    onPointerUp: _onUp,
    onPointerCancel: _onUp,
    onPointerPanZoomUpdate: (event) {
      if (event.scale == 1 && !_pinching) return;
      if (!_pinching) _startPinch(event.localPosition, 1);
      _pinch(event.localPosition, event.scale);
    },
    onPointerPanZoomEnd: (_) => _endPinch(),
    child: NotificationListener<ScrollNotification>(
      onNotification: _onScroll,
      // Music runs from the left in any language.
      child: Directionality(
        textDirection: TextDirection.ltr,
        child: LayoutBuilder(builder: _build),
      ),
    ),
  );

  void _tell(ValueChanged<Offset> of, PositionedGestureDetails at) {
    final point = _toScore(at.localPosition);
    if (point != null) of(point);
  }

  /// Around all of the view: beside the score is a place too.
  Widget _tapping(Widget child) {
    final onTap = widget.onTap, onLongPress = widget.onLongPress;
    return GestureDetector(
      behavior: HitTestBehavior.opaque,
      onTapUp: onTap == null
          ? null
          : (d) {
              // Of a screen reader, without a finger.
              final isAsked = d.kind == PointerDeviceKind.unknown;
              if (isAsked || (_canTap && !_several)) _tell(onTap, d);
            },
      onLongPressStart: onLongPress == null
          ? null
          : (d) {
              // Without a finger it is a screen reader's.
              if (!_several || _pointers.isEmpty) _tell(onLongPress, d);
            },
      child: child,
    );
  }

  Widget _build(BuildContext context, BoxConstraints constraints) {
    var size = constraints.biggest;
    if (!size.isFinite) {
      size = constraints.constrain(_Frame(widget, Size.zero).whole);
    }
    // A preview of a pinch is what is there, larger or smaller.
    final frame = _Frame(widget, size, zoom: _zoom);
    final last = _frame, held = _held;
    if (_pinching && last != null && held != null) {
      final score = _sameIn(last, frame, held.score);
      _held = (score: score, view: held.view);
      _put(frame, frame.toContent(score) - held.view / _zoom);
    } else {
      _enter(frame);
    }
    return SizedBox.fromSize(
      size: size,
      child: _tapping(
        ClipRect(
          child: OverflowBox(
            alignment: Alignment.topLeft,
            minWidth: 0,
            minHeight: 0,
            maxWidth: frame.size.width,
            maxHeight: frame.size.height,
            child: Transform.scale(
              scale: _zoom,
              alignment: Alignment.topLeft,
              child: SizedBox.fromSize(
                size: frame.size,
                child: _scrolling(frame),
              ),
            ),
          ),
        ),
      ),
    );
  }

  Widget _scrolling(_Frame frame) {
    final physics = _pinching ? const NeverScrollableScrollPhysics() : null;
    final endless = frame.endless;
    final scrolls = SingleChildScrollView(
      key: ValueKey(frame.axis),
      controller: _across,
      scrollDirection: flipAxis(frame.axis),
      physics: physics,
      primary: false,
      child: _Shifted(
        by: _across.hasClients ? _across.offset : 0,
        width: endless ? null : max(frame.whole.width, frame.size.width),
        height: endless ? max(frame.whole.height, frame.size.height) : null,
        child: Stack(
          children: [
            ListView.custom(
              controller: _along,
              scrollDirection: frame.axis,
              physics: physics,
              padding: endless
                  ? frame.padding
                  : EdgeInsets.only(
                      left: frame.origin.dx,
                      top: frame.padding.top,
                      bottom: frame.padding.bottom,
                    ),
              itemExtentBuilder: (i, _) =>
                  i < frame.count ? frame.extents[i] : null,
              childrenDelegate: _Pieces(
                (context, i) => Align(
                  alignment: Alignment.topLeft,
                  child: _piece(frame, i),
                ),
                childCount: frame.count,
                extent: endless
                    ? frame.whole.width - frame.padding.horizontal
                    : frame.whole.height - frame.padding.vertical,
              ),
            ),
            if (endless && widget.holdSigns)
              Positioned.fill(
                top: frame.padding.top,
                child: IgnorePointer(
                  child: RepaintBoundary(
                    child: CustomPaint(
                      painter: HeldPainter(
                        layout: layout,
                        texts: widget.texts,
                        space: frame.space,
                        leftEdge: () => frame.toScore(Offset(_scroll.dx, 0)).dx,
                        layers: widget.layers,
                        repaint: _along,
                      ),
                    ),
                  ),
                ),
              ),
          ],
        ),
      ),
    );
    final behavior = ScrollConfiguration.of(context);
    // Always there: scroll views that are moved in the tree lose their place.
    return ScrollConfiguration(
      behavior: widget.fingerScrolls
          ? behavior
          : behavior.copyWith(dragDevices: _notFingers),
      child: scrolls,
    );
  }

  static const _notFingers = {PointerDeviceKind.trackpad};

  /// The systems that reach into a piece.
  ({int first, int end}) _systemsIn(int i) {
    if (layout.endless) return (first: 0, end: layout.systemCount);
    if (layout.pageCount > 0) return layout.systemsOf(i);
    final region = layout.systemRegion(i);
    // What stands around the next system may reach in between that of this
    // one, and the other way round.
    bool reaches(int other) =>
        other >= 0 &&
        other < layout.systemCount &&
        layout.systemExtent(other).top < region.bottom &&
        layout.systemExtent(other).bottom > region.top;
    return (
      first: reaches(i - 1) ? i - 1 : i,
      end: reaches(i + 1) ? i + 2 : i + 1,
    );
  }

  Widget _piece(_Frame frame, int i) {
    final cursor = widget.cursor, colors = widget.colors;
    final region = frame.regionOf(i), wide = frame.layersOf(i);
    final (:first, :end) = _systemsIn(i);
    final space = frame.space;
    final pixelRatio = _pixelRatio;
    // Apart, so that a moving cursor leaves the picture of the score.
    Widget apart(CustomPainter painter) =>
        RepaintBoundary(child: CustomPaint(painter: painter));
    Widget? layers({required bool below}) {
      final some = widget.layers.where((l) => l.below == below).toList();
      return some.isEmpty
          ? null
          : Positioned(
              left: (wide.left - region.left) * space,
              top: (wide.top - region.top) * space,
              width: wide.width * space,
              height: wide.height * space,
              child: ClipRect(
                child: apart(
                  LayersPainter(
                    layers: some,
                    layout: layout,
                    space: space,
                    region: wide,
                  ),
                ),
              ),
            );
    }

    final picture = ClipRect(
      child: Stack(
        fit: StackFit.expand,
        children: [
          apart(
            ScorePainter(
              layout: layout,
              texts: widget.texts,
              space: space,
              region: region,
              first: first,
              end: end,
              pixelRatio: pixelRatio,
              selected: widget.selected,
            ),
          ),
          if (colors != null)
            apart(
              ColorsPainter(
                layout: layout,
                texts: widget.texts,
                space: space,
                region: region,
                first: first,
                end: end,
                pixelRatio: pixelRatio,
                colors: colors,
              ),
            ),
          if (cursor != null)
            apart(
              CursorPainter(
                layout: layout,
                cursor: cursor,
                shape: widget.cursorShape,
                color: widget.cursorColor ?? widget.texts.theme.cursor,
                space: space,
                region: region,
              ),
            ),
        ],
      ),
    );
    return SizedBox.fromSize(
      size: region.size * space,
      child: Stack(
        fit: StackFit.expand,
        clipBehavior: Clip.none,
        children: [
          if (layout.pageCount > 0) ColoredBox(color: widget.texts.theme.paper),
          ?layers(below: true),
          picture,
          ?layers(below: false),
        ],
      ),
    );
  }
}

/// A box that is laid out again when the scroll view around it was put
/// elsewhere, which that does not notice by itself.
class _Shifted extends SizedBox {
  const _Shifted({required this.by, super.width, super.height, super.child});

  final double by;

  @override
  RenderConstrainedBox createRenderObject(BuildContext context) =>
      _RenderShifted(
        by,
        super.createRenderObject(context).additionalConstraints,
      );

  @override
  void updateRenderObject(BuildContext context, _RenderShifted renderObject) {
    super.updateRenderObject(context, renderObject);
    renderObject.by = by;
  }
}

class _RenderShifted extends RenderConstrainedBox {
  _RenderShifted(this._by, BoxConstraints constraints)
    : super(additionalConstraints: constraints);

  double _by;
  set by(double by) {
    if (by == _by) return;
    _by = by;
    markNeedsLayout();
  }
}

/// The pieces of a list that knows how long all of them are, where one of
/// Flutter's guesses from those built so far.
class _Pieces extends SliverChildBuilderDelegate {
  const _Pieces(
    super.builder, {
    required super.childCount,
    required this.extent,
  });

  final double extent;

  @override
  double? estimateMaxScrollOffset(
    int firstIndex,
    int lastIndex,
    double leadingScrollOffset,
    double trailingScrollOffset,
  ) => extent;
}
