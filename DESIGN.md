# dialtone: design

What the finished game is and the order to build it in. The mechanics that already exist are
described in [docs/phonebooks.md](docs/phonebooks.md); this file is about where they lead.

## The premise

You wake up at a desk in a call centre. There is a phone, a phone book and a headset. You do not
remember applying. The company never says its name on the phone and never says what it sells: you
are paid a little for every call that rings and more for a "sale", and nobody tells you what was
sold. A supervisor you never see rings to check your numbers.

The building has four floors and you start on the bottom one. Each floor calls a different kind of
number, and each floor has someone on it who wants out.

## Tone

The model is Hotline Miami's answering machine: a phone message that sounds like an ordinary errand
and is an order. The corp line in this game works the same way. Its quota calls stay cheerful and
dull on the surface (a customer at an address "is expecting to hear from us", a book "needs closing
out by Friday"), and what a call or a "sale" actually does to the person on the other end is never
said. The player works it out from what changes: a number that bought comes back later as a click,
a name from one floor turns up in the next floor's book. No character ever explains the company.

## The cast

- **You.** Never speak on the line; the pitch happens off screen, in the gap before the caller's
  answer.
- **The supervisor.** An office at the end of a long corridor; nobody has seen him leave it. Dark,
  fed up, and as stuck as you are: he resents checking on you because someone checks on him. Voiced
  (welcome, quota met, quota missed, warnings, his own rings, missed calls, promotions, end of shift).
- **The insider.** Somebody one floor up who leaves sticky notes in your books and calls from a phone
  they should not be using. Quiet, quick, scared, wants out. Voiced (first call, hints, warnings,
  pleas, getting cut off, the last call).
- **The callers.** Fifty-odd people across residential, small business and corporate numbers, each
  with a home and a temper, three takes per line.

## Why you get promoted

Promotion is the prestige reset, and the story is the reason to take it: **the only way out of the
building is up.** Every floor's insider tells you the same thing in a different way, and a floor's
last note can only be answered from the floor above. Taking the promotion costs you your desk (cash,
lines, the autodialer, the books) and moves you to where the next note is. Perks, bought with the standing a
transfer pays, stay with you from floor to floor.

Each floor also shows more of the machine and never its edge. The line board on your desk lights
for calls that are not yours, a few on the ground floor and more on every floor after; the corp's
money does not run out, whatever the quota says. That is why the ending is a choice and not a win:
nobody stops the company, you only stop answering it.

## Transfers and big numbers

The first person to finish the game found no reason to ever start a floor over. That is the hole this fills. Two
resets, two jobs:

- **A promotion moves you up.** New floor, new books, the story. It costs the desk (cash, books, lines, gear) and
  pays nothing. What you earned since your last transfer still counts towards the next one, so there is nothing
  to gain from transferring on the last day before it.
- **A transfer keeps you on the floor and makes you better.** Same floor, new desk: the cash, the books, the
  lines and the gear go, and you are paid standing for everything earned since the last one. It is the only
  source of standing and the only place perks are bought. Open from the floor's first finished book on.

**The game never says when.** The office shows what a transfer pays now, a plain number that grows with what you
earn. No colour, no prompt, no line from the supervisor. Working it out is the game.

**The wall.** The length of a floor was its count of numbers, because the corp advances any book you cannot
pay for: money only bought gear. So a floor also has a target, the money it wants earned at this desk before
anyone is promoted, and nobody goes up in debt. One pass through the books does not reach it without perks.
Past the last book you can go on: a number already called can be listed and dialed again for a quarter of the pay. That works, slowly.
A transfer and a second pass is faster.

**Perks multiply.** A few percent was not worth noticing.

| Perk | A level does |
|---|---|
| Rate | every call pays double |
| Closer | sales pay double again |
| Head start | cash on the new desk, ten times more a level |
| Second line | one level: every desk starts with two lines |
| Own autodialer | one level: every desk starts with one |
| Fast talker, Warm voice, Bulk buyer | as they are, and levels already bought stay |

Standing is the square root of everything earned in the game so far, less what earlier transfers paid: four times
the money is twice the standing, and many quick transfers pay no more than one. A dollar counts for less on each
floor up, but there are so many more of them that a floor pays about ten times the standing of the one below. A
doubling costs five times as much each time. Standing held in an older save can be spent at
the first transfer.

**Money grows by floor**: dollars on the ground floor, thousands on the second, millions and billions on the
third, trillions at the top, and past 999T it reads 1.23e15. `src/amount.hh` holds it: six digits and an
exponent, exact below a million, integers only.

**What a transfer keeps.** The floor's numbers stay the same and the dead ones stay crossed out: you remember
them. So a second pass is shorter. The sticky notes, the insider's calls you took, the corp's errand and the last
number stay where they were. No beat plays twice, and none needs a player who never transfers.

**After an ending** the perks go back down to the ground floor with you, and there is more than one ending.

**The lengths** come from `make run` in `tools/host_sim`: a bot plays whole games in eight ways, from never
transferring to transferring at every chance. A game with transfers takes it 1 to 1.7 hours. Never doing it does
not get anyone to the top. Running it spoils the answer to "when", so the table is not in here.

## The acts

Each act is one floor, one category of phone book, one insider and one promotion.

**Act 1, the ground floor: residential.** Four books of houses on ordinary streets. The supervisor's
welcome, quotas that grow with your lines, the corp calling back when you ignore it. When the last
residential number has been called, a sticky note turns up in the book with a number written on it.
The insider answers: they found your numbers, you are new, that is why it has to be you, and the
door to the next floor only opens for a promotion. Ends on the first promotion. (In the game today,
up to the note.)

**Act 2, the second floor: small business.** Shops, garages, a dentist, a pizza place. The books cost
more and pay more. The insider's notes come with hints that are true (some numbers click and are not
real; a second line is the way out) and warnings that get darker: they moved my desk, someone left a
note before me and they are gone now. The dud numbers, it turns out, are the old desks: every number
that clicks used to be somebody's line on this floor. Each finished book has a note on its last page with one
of those numbers, and when you call it now, she picks up. Ends when the insider's last call says they are
out, and asks you to follow.

**Act 3, the third floor: large business.** Switchboards and receptionists who have heard every
pitch. Few numbers per book, slow pick-ups, big sales. The corp line starts giving errands with each
quota: call this firm before noon, make sure this office hears the offer twice. They read as sales
targets. What the player can see is the after: a firm you were told to call twice stops answering,
and its number shows up in the next book as a click. What the company sells is the calls themselves,
and the books you buy were written by people like you; nobody says so, the books and the corp line
show it. Ends on the third promotion.

**Act 4, the top floor: the executives.** Direct lines, assistants, and one unlisted number that the
last insider leaves you. It rings at the end of the long corridor. The supervisor answers ("You were
always going to ring me."): there is nobody above him, there never was, the top floor is his office, and
he has been calling himself through you. The last call is yours to make: hang up every line, and the
game ends on a dial tone.

## Three endings

The branch is one errand. On the third floor the corp line's first errand names the insider's own
number, the one from the sticky note, and says nothing about whose it is. It reads like every other
errand. Call it twice and the insider is "taken care of" like any other closed number; let it lapse
and they are still out there. The game never asks the question and never points at it.

- **The chair (bad).** You closed the insider's number. At the end of the corridor the supervisor
  answers, and he is pleased for once: the chair is yours, he is going home. There is no L2. Your
  phone rings, a new hire's voice says hello, and the game ends with you on the supervisor's line.
- **The dial tone (good).** You let the insider's errand lapse. The call at the end of the corridor
  plays as it does now, and before the supervisor picks up the insider gets one line in: they are out.
  You hang up every line and the game ends on a dial tone.
- **The street (secret).** Only for a player who let the insider live and still remembers the number
  on the sticky note from the ground floor. Dialled from the top floor, it is in no book and on no
  line of the corp's, and it rings outside the building. The insider answers and tells you about the
  door on the ground floor nobody uses. You never make the last call: the game ends with the building
  ringing behind you, unanswered.

Nothing on screen marks which ending is coming, and the office never shows the insider's number again.

After any ending, the office offers a new game with your standing kept, for anyone who wants to run
the building again faster, or differently.

## What each act adds

| Act | Books | New mechanic | Story beats |
|---|---|---|---|
| 1 residential | 4 (in) | lines, autodialer, quotas, the corp's calls (in) | welcome, the first note (in) |
| 2 small business | 4 (in) | the insider rings during play; notes in the book point at real numbers (in) | 4 notes, one a book, warnings, the last call (in) |
| 3 large business | 3 | gatekeepers: a receptionist line that must be answered before the real number rings | the product revealed |
| 4 executives | 3 + the unlisted number | the supervisor's office line; quotas set by nobody | the ending |

## The screen

- **The desk shows it if it can.** The number you dial is on the phone's display, busy lines are lamps on
  the line board, the autodialer has its own readout, and what has been called is crossed out in the book.
  Nothing on the desk is repeated as text over it.
- **What is left:** your cash, a bar with what the desk has made of what the floor wants, the quota while there
  is one, and one line at the foot of the screen. The bar is always there, on the open book, supplies and the
  office too, and never shows cash. Full with something still missing, it says what. The foot of the screen
  line is your phone ringing, then who you are talking to, then news, then the supervisor for seven seconds,
  then the keys.
- **Nothing is spent unseen.** News only counts its seconds while it is on screen: behind the open book or
  another line it waits. What moves the game on (the next book, a promotion, a note to call) is never only
  news: it stays, on the open book too, until it is done.
- **One phone.** It never rings during a call of yours or while somebody is speaking, and never for two people
  at once. A call says who it is before you answer, and one that matters comes again if you miss it.
- **No panels and no bands.** Text sits straight on the scene with a black outline, baked into the font. If
  it does not read somewhere, move it; do not put a box under it. A page of text (the office, supplies, a
  promotion, a phone scene) turns the office lights down instead.
- **The book is an object**, so it has a background, the one thing besides the bar that does: paper, ink, a highlighter on the
  number you are at, a line through the ones you called.
- **Buttons are drawn, not named.** Icons are characters in the font (`src/ui.hh`).
- Text stays within x 16-304 and y 10-228. One text size and one for the cash.
- **Textures are procedural or public domain, never generated by a model.** Anything not drawn by a script
  in `tools/` is listed in CREDITS.md with its source, author, licence and edits.

## Voice lines

What exists in [dialtone-assets](https://github.com/rixnobis/dialtone-assets) and where it goes:

- callers (residential 36 voices, small business 14, corporate 12): greet, callback, odd, hangup, no-sale,
  sale. Large business and the executives share the corporate callers.
- supervisor: welcome, met, missed, warn, ring, missed call, promote, done.
- insider: first, hint, warn, plea, cut, last. The cuts end her calls; two of the others each answer the number
  on a small business note.
- scene lines: the note call, the insider's seven calls and the three endings each have their own lines, one
  per row on screen, played in order (`end_*`, `note_call`, `note_beat`).

## Build order

1. One game, new fonts: v3-pre1.
2. This document.
3. Play what is recorded: supervisor rings, missed calls and promotions, the insider's act 1 call.
4. Act 2: the small business books and the insider's calls: v3-pre2.
5. Act 3: large business books, the corp line's errands, the line board, the insider: v3-pre3.
   Gatekeepers came after it. Large business still has no voices of its own.
6. Act 4: the executive books, the unlisted number, the ending, new game with standing kept: v3-pre4.
7. The first person's playthrough, start to an ending (v3-pre8): v3-pre9 is what it turned up. The target for the
   whole game is 1 to 1.5 hours.
8. Transfers, and money past what 32 bits hold: v3-pre10.
9. Still to do before a release: a person's opinion of the lengths above, and booting the disc itself on a
   PlayStation.

Every step is checked in pcsx-redux before it ships. A development build, loaded over serial and without
voices, runs on an SCPH-5501 and an SCPH-7001.
