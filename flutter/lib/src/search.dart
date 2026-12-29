/// The last of [count], in order, that is so; 0 when none is.
int lastWhere(int count, bool Function(int i) isSo) {
  var from = 0, end = count;
  while (end - from > 1) {
    final middle = (from + end) ~/ 2;
    if (isSo(middle)) {
      from = middle;
    } else {
      end = middle;
    }
  }
  return from;
}
