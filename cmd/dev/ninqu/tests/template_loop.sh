# a template that uses itself stops with a message, not a stack
. "$LIB"
cat > ninqu.rules <<'X'
(template T () (use T))
(use T)
X
fails "templates use one another" all
