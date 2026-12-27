# BACKEND=auto runs the runner the build chose (NINQU_AUTO, auto in this build): a generator on PATH runs, and
# BACKEND=internal runs ninqu's own steps without it
. "$LIB"
mkdir bin
cat > bin/samu <<'Y'
#!/bin/sh
echo generator >> ran
Y
chmod +x bin/samu
cat > ninqu.rules <<'Y'
(rule A (out a) (exec touch a))
Y
PATH="$PWD/bin:$PATH" "$NINQU" -DNINJA_TRY=samu -DBACKEND=auto -f ninqu.rules A > /dev/null 2>&1
test -f ran || { echo "BACKEND=auto did not run the generator"; exit 1; }
test ! -e a || { echo "BACKEND=auto ran the steps itself as well"; exit 1; }
rm -f ran
PATH="$PWD/bin:$PATH" "$NINQU" -DNINJA_TRY=samu -DBACKEND=internal -f ninqu.rules A > /dev/null 2>&1
test ! -e ran || { echo "BACKEND=internal ran the generator"; exit 1; }
test -f a || { echo "BACKEND=internal did not make a"; exit 1; }
