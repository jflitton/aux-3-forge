# vim's checks in A/UX, run by tools/build-port.py --test with pkg, the package, ptyrun and
# vim's own tests (vimtests.tar) in /usr/local/bin. ptyrun types at vim on a pseudo-terminal;
# each check looks for something only those keys' working gives. The sessions run side by
# side, and each quits vim itself.
B=/usr/local/bin
V=/usr/local/share/vim
fail=0
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
same() { if [ "$1" = "$2" ]; then check 0 "$3"; else check 1 "$3: got '$1'"; fi; }
# saw SESSION TEXT WHAT: that session's screen output has TEXT
saw() { grep "$2" $T/$1.tty >/dev/null; check $? "$3"; }
# session NAME KEYS... -- PROGRAM...: ptyrun, less the NULs that pad for a slow terminal
session() { s=$1; shift; ptyrun "$@" 2>&1 | sed 's/\^@//g' >$T/$s.tty; }

pkg install -y $B/vim-*.pkg; check $? "pkg install"
pkg files vim | sed 10q
T=/tmp/vimtest
mkdir $T $T/home $T/home2 && cd $T || exit 1
HOME=$T/home TERM=mac2cs SHELL=/bin/sh
export HOME TERM SHELL

vim --version >version
grep 'IMproved 6.4 ' version >/dev/null; check $? "runs: vim --version"
grep 'patches: 2-9' version >/dev/null; check $? "  has vim's own patches"
grep 'Modified by' version >/dev/null; check $? "  says it was modified, as its license asks"
ls $B/vi $B/ex $B/view $B/vimtutor >/dev/null 2>&1; same $? 2 "leaves A/UX's vi, ex and view alone"
vim --nosuch >out 2>&1; same $? 1 "an option it doesn't know: exit status"
grep 'Unknown option' out >/dev/null; check $? "  and message"

echo 'one two one' >ex.txt
echo '%s/one/1/g
wq' | vim -e -s ex.txt; same "`cat ex.txt`" "1 two 1" "edits from a script, as ex does"
echo 'Hello, xxd' >x
same "`xxd x`" "0000000: 4865 6c6c 6f2c 2078 7864 0a              Hello, xxd." "xxd shows a file in hex"
xxd /bin/ls | xxd -r | cmp - /bin/ls; check $? "  and back"

# vim's own tests, a few at a time in folders of their own. 11 needs gzip, 16 the GUI and
# 50 Windows. 3 sets its options with a modeline, which this vim has off. (Only 3 goes
# through sed, as A/UX's drops the NULs that others have.)
own() {
	d=$1; shift
	mkdir $d; cd $d; tar xf $B/vimtests.tar; ln -s $B/vim vim; cd testdir
	for n
	do
		rm -rf X* test.out viminfo; cp test$n.ok test.ok
		if [ $n = 3 ]; then
			sed 's/^:set nocompatible.*/&|set modeline/' test3.in >new; mv new test3.in
		fi
		HOME=$T/$d vim -u unix.vim -U NONE --noplugin -s dotest.in test$n.in \
			>/dev/null 2>&1 </dev/null
		if cmp test.out test$n.ok >/dev/null; then echo $n >>$T/$d.ok
		else echo "test$n:"; diff test.out test$n.ok | sed 20q; fi
	done >$T/$d.out 2>&1
}
(own own1 1 2 3 4 5 6 7 8 9 10 12 13) &
(own own2 14 15 17 18 19 20 21 22 23 24 25 26) &
(own own3 27 28 29 30 31 32 33 34 35 36 37 38 39) &
(own own4 40 41 42 43 44 45 46 47 48 49 51 52) &
wait
same "`cat own?.ok | wc -l | sed 's/ //g'`" 49 "vim's own tests: 49 of them"
cat own?.out

echo 'main()
{
	/* a comment */
	return 0;
}' >hello.c
for i in 1 2 3 4 5 6 7 8 9; do echo "line $i"; done >nine
sed 's/line 5/line five/' nine >nine2
echo 'text
vim: set tabstop=3:' >mode
cp mode mode2
echo 'set nocompatible' >home2/.vimrc
echo 'before' >crash
echo 'three small words' >undo
echo 'one two three' >ends
cp ends typing
cp ends still
cp ends back; echo last >>back
echo 'item 7' >count
i=1; while [ $i -le 60 ]; do echo "line $i"; i=`expr $i + 1`; done >sixty
A=`echo '\001\c'`	# CommandShell sends control-A, a letter and Return for some keys
BS=`echo '\010\c'` DEL=`echo '\0177\c'`	# the Delete key above Return sends either

session edit 'ifirst\rsecond\rthird\e' '\eOA\eOA' 'x' '\eOBA\eOD\eOD-' '\e' ':wq\r' -- $B/vim new &
session undo 'dw' 'dw' 'u' 'u' ':r !expr 6 \\* 7\r' 'ZZ' -- $B/vim undo &
session syn ':set ft?\r' ':syntax on\r' ':set ft?\r' ':hardcopy >hello.ps\r' '\r' ':q!\r' \
	-- $B/vim hello.c &
session help ':help folding\r' ':help license\r' ':qa!\r' -- $B/vim &
session diff ':echo "diff=" . &diff "windows=" . (winbufnr(2) > 0)\r' ':qa!\r' \
	-- $B/vimdiff nine nine2 &
session mode ':set ts? ml? cp?\r' ':q!\r' -- $B/vim mode &
(HOME=$T/home2; session mode2 ':set ts? ml? cp?\r' ':q!\r' -- $B/vim mode2) &
wait
session ends "${A}P\r" 'x' "${A}S\r" 'x' 'w' "${A}O\r" ':wq\r' -- $B/vim ends &
session typing 'wi' "${A}P\r" 'E' "${A}S\r" 'H' "${A}O\r" '\e' ':wq\r' -- $B/vim typing &
session count "$A" ':wq\r' -- $B/vim count &
keys=
for k in A B C D E F G H I J K L M N; do keys="$keys$A$k\r"; done
session still 'w' "$keys" '\eOP' ':wq\r' -- $B/vim still &
session names 'i' "$keys" '\r\eOP\eOQ\eOR\eOS\e' ':wq\r' -- $B/vim names &
session f1 "$A@\r" ':qa!\r' -- $B/vim &
(HOME=$T/home2; session back 'A' "$BS$DEL" '\e' 'j0i' "$BS" '\e' ':wq\r' -- $B/vim back) &
session pages "${A}Q\r" ':echo "down=" . line(".")\r' "${A}T\r" \
	':echo "up=" . line(".")\r' "${A}R\r" ':qa!\r' -- $B/vim sixty &
wait
session dir ':q!\r' -- $B/vim $T/home2 &
session crash 'olost\e' ':preserve\r' ':set shell=/bin/ksh\r' ':!kill -9 $PPID\r' \
	-- $B/vim crash &
session stty ':q!\r' -- /bin/sh -c "stty -a >before; $B/vim nine; stty -a >after" &
(TERM=nosuch; session term '\r' ':q!\r' -- $B/vim nine) &
wait
ls .crash.swp >/dev/null; check $? "keeps a swap file when it's killed"
session recover '\r' ':w! saved\r' ':q!\r' -- $B/vim -r crash
session hangup -- $B/vim crash

same "`cat new`" "firs
seco-nd
third" "types, moves with the arrow keys and saves"
same "`cat undo`" "three small words
42" "undoes more than one change, and reads in a command's output"
same "`cat ends`" "ne wo thre" "the End, Home and forward Delete keys"
same "`cat typing`" "Hne two threeE" "  and while typing"
saw pages 'down=22' "  Page Down"
saw pages 'up=23' "  Page Up"
saw pages 'help.txt' "  Help"
saw f1 'help.txt' "  F1 opens the help"
same "`cat still`" "one two three" "  F2 to F15 and Num Lock don't change the text"
same "`cat names`" "<F2><F3><F4><F5><F6><F7><F8><F9><F10><F11><F12><F13><F14><F15>
=/*" "  vim knows each of them, and =, / and * on the numeric keypad"
same "`cat back`" "one two thrlast" "the Delete key above Return deletes older text and joins lines"
saw still '\\e\[?1h\\e>' "  asks the numeric keypad for digits"
grep '\\e=' *.tty >/dev/null; same $? 1 "    and never for its own codes"
same "`cat count`" "item 8" "  and control-A by itself still adds 1"
saw syn 'filetype=\\e' "highlighting and file types are off to begin with"
saw syn 'filetype=c' "  and :syntax on knows a C file"
saw syn '\\e\[[47]m/\* a comment \*/' "  and shows its comments differently"
grep '^%!PS' hello.ps >/dev/null; check $? ":hardcopy writes PostScript"
saw help 'fold.txt' ":help finds a subject"
saw help 'VIM LICENSE' "  and the license"
saw diff 'diff=1 windows=1' "vimdiff shows two files side by side"
saw diff '\\e\[7m5\\e' "  and marks what differs, with A/UX's diff"
saw diff '\\e\[mline 4\\e' "  and not what doesn't"
saw mode 'nocompatible' "works as vim, not as strict vi"
saw mode 'nomodeline' "modelines are off"
saw mode 'tabstop=8' "  so a file's own settings aren't used"
saw mode2 'nomodeline' "  nor if a .vimrc has 'set nocompatible'"
saw dir '\.vimrc' "opens a folder as a list of its files"
same "`cat saved`" "before
lost" "recovers what a killed vim hadn't saved"
saw hangup 'ATTENTION' "warns about the swap file it left"
saw hangup 'status 256' "  and exits if the terminal closes then"
cmp before after; check $? "leaves the terminal as it was"
saw term "not known" "says it doesn't know a terminal"
saw term 'line 1' "  and opens the file anyway"
if [ $fail != 0 ]; then
	for s in *.tty; do echo "--- $s:"; cat $s; done
	ls -la . home
fi
cd /
rm -rf $T

echo '" ours' >>$V/vimrc
pkg remove -y vim; check $? "pkg remove"
ls $B/vim $B/vimdiff $B/xxd $V/vim64 $V/changes >/dev/null 2>&1; same $? 2 "  removed its files"
same "`tail -1 $V/vimrc`" '" ours' "  and kept a vimrc that was changed"

exit $fail
