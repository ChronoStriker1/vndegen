license_stage() {
  out=$1
  part="$out.part.$$"
  rm -rf "$part" && mkdir -p "$part"
}

license_publish() {
  if diff -rq "$part" "$out" >/dev/null 2>&1; then
    rm -rf "$part"
  else
    rm -rf "$out" && mv "$part" "$out"
  fi
}
