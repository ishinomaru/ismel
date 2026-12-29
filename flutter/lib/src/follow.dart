import 'dart:math';
import 'dart:typed_data';

import 'layout.dart';
import 'score.dart';

/// Where playback is along an endless layout at any millisecond, for a score
/// that flows past a line.
///
/// Music is not set in proportion to its time, so that a line that is over
/// each note just when it sounds would go by fits and starts. This one is
/// evened out over the time around, and at its notes in the middle of that.
class FollowPath {
  /// [timeAt] tells what is played at a millisecond, up to [duration], and
  /// [beat] is how long one is: half of it on either side is evened out.
  factory FollowPath(
    ScoreLayout layout, {
    required double duration,
    required ScoreTime Function(double ms) timeAt,
    double beat = 600,
  }) {
    final count = max(duration / _step, 0).ceil() + 1;
    final path = Float64List(count);
    final seams = [0];
    var x = 0.0;
    ScoreTime? last;
    for (var i = 0; i < count; i++) {
      final time = timeAt(min(i * _step, duration));
      x = layout.placeOf(time)?.x ?? x;
      path[i] = x;
      if (last != null && !_goesOn(last, time)) seams.add(i);
      last = time;
    }
    return FollowPath._(path, seams..add(count))
      .._even((beat / 2 / _step).round());
  }

  FollowPath._(this._path, this._seams) : _jumps = _seams.toSet();

  static const _step = 40.0;

  final Float64List _path;

  /// Where each stretch without a jump begins, and the end.
  final List<int> _seams;
  final Set<int> _jumps;

  /// Whether the music goes on from one time to the other, and not somewhere
  /// else as for a repeat. How far apart they are drawn does not tell: a bar
  /// line with new signs can take as much room as a short measure.
  static bool _goesOn(ScoreTime from, ScoreTime to) =>
      to.measure == from.measure
      ? to.at >= from.at
      : to.measure == from.measure + 1;

  void _even(int half) {
    final sums = Float64List(_path.length + 1);
    for (var i = 0; i < _path.length; i++) {
      sums[i + 1] = sums[i] + _path[i];
    }
    for (var s = 0; s + 1 < _seams.length; s++) {
      final first = _seams[s], last = _seams[s + 1] - 1;
      for (var i = first; i <= last; i++) {
        // As much before as after, or the line would be ahead or behind.
        final reach = min(half, min(i - first, last - i));
        _path[i] = (sums[i + reach + 1] - sums[i - reach]) / (2 * reach + 1);
      }
    }
  }

  /// In staff spaces from the left of the layout.
  double xAt(double ms) {
    final at = (ms / _step).clamp(0.0, _path.length - 1.0);
    final i = at.floor();
    if (i + 1 >= _path.length || _jumps.contains(i + 1)) return _path[i];
    return _path[i] + (at - i) * (_path[i + 1] - _path[i]);
  }
}

/// A playback position that moves evenly from frame to frame.
///
/// What an audio engine reports moves with its buffers. This runs on the
/// frames' own time, and lets what is reported only pull at it.
class Playhead {
  /// How much of a difference to what is reported is made up in a frame, and
  /// how many milliseconds of it are no drift but a jump.
  static const _pull = 0.25, _jump = 150.0;

  double _ms = 0;
  Duration? _frame;

  double get ms => _ms;

  /// To where it is put, as when it stops or is sought. The time until the next
  /// frame does not count.
  void set(double ms) {
    _ms = ms;
    _frame = null;
  }

  /// The position in a frame, by the time a ticker gives and the millisecond
  /// that is [reported]. [speed] is that of the milliseconds.
  double advance(Duration frame, double reported, {double speed = 1}) {
    final last = _frame;
    _frame = frame;
    if (last == null) return _ms = reported;
    _ms += (frame - last).inMicroseconds / 1000 * speed;
    final off = reported - _ms;
    return _ms = off.abs() > _jump ? reported : _ms + off * _pull;
  }
}
