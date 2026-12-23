# Phone books

You are stuck at a desk making cold calls
for a corporation that never says what it sells, and you do not remember applying. The corporation
pays a little for every call that rings and a bonus for a sale. Buy phone books and work through
them, number by number. Somebody higher up is watching your numbers.

What is in: the four residential books, lines, an autodialer that grows into a bank of calls, the
corp on the phone, the notes, and four floors by promotion: residential, small business, large
business and the executives, with the ending on the top floor.

![The open book](img/books-panel.png)

## Controls

| Button | Does |
| --- | --- |
| D-pad | move over the keypad |
| X | dial the key under the cursor |
| O | take back the last digit you dialed |
| L2 | hang up your call |
| R2 | answer your phone when it rings; otherwise open the book at the next number nobody has called |
| Triangle | open and close the phone book |
| L1 / R1 | move up / down the book (book open); past either end, your next or previous book |
| Square | put the number under the cursor on the autodialer's list, or take it off |
| Square, held 1 s | empty the autodialer's list (book open) |
| Select | supplies, in three tabs: lines, the autodialer and its parts, phone books |
| L1 / R1 (supplies open) | switch tab |
| START | the office: the floor's books and target, transfer, promotion, musak, the how-to-play card |

## The screen

The desk shows most of it. The number you dial is on the phone's own display, the line board has a
lamp for each of your lines, and the autodialer has a readout of its own. Written over it are only:

- top left, your cash, and what you owe beside it if the corp advanced you a book;
- under that, a bar with what this desk has earned of what the floor wants, `$310 / $700`. It stays with the
  book, supplies and the office open, and a new desk starts it empty. Once it is full it says what else is
  missing, `12 numbers left` or `$27 still owed`, and when nothing is, "Promotion ready". It flashes and plays a few
  notes when it fills up and when the promotion is there;
- under the bar, the quota as `Quota 5/8`;
- over the phone, what the call came to;
- at the foot of the screen, one line at a time: your phone ringing, news, the supervisor, or the keys.

The book is a page you can leave open while you dial. Supplies, the office, a promotion and a transfer
take the whole screen.

## Calling

Open the book (Triangle), read a number, close it or leave it open, and dial it on the keypad.
Every number is 555 and four digits. After the seventh digit the call connects and one of these
happens:

| Outcome | How often | Holds the line | Pays | The book marks it |
| --- | --- | --- | --- | --- |
| not in service | the book's dud chance, fixed per number | a moment | nothing | a cross |
| they listen and buy | about a third of the pick-ups | the whole pitch, 4 s | fee + bonus | a `$` |
| they listen, then "no thanks" | the other two thirds | 2.5 s | fee | a dash |
| no answer (two rings, 8 s) | half of the rest | 8 s | fee | a dash |
| hello, not interested, click | the other half | under a second | fee | a dash |

A phone that picks up does so after the first ring (2.2 to 3.7 s), a little later if the caller's
voice is still loading off the CD. While somebody is listening you cannot tell a sale from a waste of time: the phone says
"Go on..." either way. A dud answers with the fast busy tone, which stops after a
second and a half or as soon as you dial the next digit. A dud stays a dud. Somebody who already
bought hangs up on you every time after, so a number that was sold to only pays the fee again; any other
one may still buy. A number that is in no book of yours is not in service. You can
hang up (L2) at any time, but a call you hang up on pays nothing.

R2 (when the corp is not ringing) opens the book at the next number nobody has called, from the
cursor on, then in your other books. It skips the numbers on the autodialer's list unless nothing
else is left.

![A sale](img/books-sale.png)

## The books

Every number in a book has to be called once (any outcome) to finish it. Books are bought in
supplies (Select). Supplies has three tabs, switched with L1/R1: Lines, Autodialer (the dialer and
its parts) and Books. A tab with something you can afford right now carries a `$`, so you can
see that books are for sale. The Books tab lists each book for sale on its own row; the one under
the cursor shows only how many numbers it has and up to how many are dead. Its pick-up chance and what a
call and a sale pay you find out by dialing. A category's first book is handed to you. Finishing books puts more
of them up for sale, so after Elm Street you choose between two. If every number in the books you own has been called and
you cannot afford the cheapest book for sale, nothing could ever pay for it, so the corp advances you that
book. You owe its price: half of everything you earn goes to the debt until it is paid, and "you owe" stands
beside your cash meanwhile. Advances add up, so you are never stuck; a promotion leaves the debt behind with
the desk, and so does a transfer.

A number you call again pays a quarter of what it would have.

| Book | Numbers | Duds | Pick-up | Fee | Bonus | Price | For sale after |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Elm Street | 10 | 30% | 60% | $1 | $12 | yours | |
| Oak Avenue | 14 | 25% | 54% | $1 | $18 | $12 | 1 book done |
| Maple Heights | 19 | 20% | 48% | $2 | $28 | $27 | 1 book done |
| Pine Ridge | 24 | 15% | 42% | $2 | $40 | $54 | 2 books done |
| Main St Shops (small business) | 19 | 20% | 50% | $1200 | $18000 | yours | |

About a third of the pick-ups buy (34% residential, 36% small business; the rest are `no sale`).
Your books stand on the desk, the finished ones on a grey pile behind. When the book you are
working is finished it opens on another of yours still to finish; when there is none, the
screen says to buy the next one. L1/R1 past the end of a book turns to your next book. The numbers
are generated from a seed picked on a new game and kept in the save.

![Two books for sale after Elm Street](img/books-shop.png)

## Lines

You start with one line. Supplies sells more, up to ten, at $18 for the second on the ground floor and twice
the price for each one after. Your hand uses one line at a time and the autodialer the others, so the third is
for sale once you have an autodialer, the fourth at its level 2, and so on. Everything costs more on the floors above. A line board on the desk has a lamp
per line you own, lit while it is on a call. Your handset takes the first free line; with every
line busy the keypad gets "every line is busy".

## The autodialer starts out bad, on purpose

$15 in supplies, once you own a second line (with one line it has nothing to dial on, and the Autodialer tab says `needs a second line`). It sits on the desk in its own box with a red readout, like an alarm clock: the top
row is the number it is dialing, digit by digit (`READY` between calls, `NO LIST` with nothing to
dial), the bottom row is `L` calls going / calls it may run, and `Q` how many numbers are on its
list. Its lamp blinks while it has a call going. The phone's keypad lights only for your own
presses; you hear the tones of one of its calls, the one on the readout.

It knows nothing of the phone book: you give it a list. With the book open, Square puts the number
under the cursor on its list (a red tick in the margin), or takes it off. It works down the list, duds and all, and
a number leaves the list once it has been called. When no number of yours is left uncalled they stay on it, and it
goes round and round for a quarter of the pay. It never takes the line your handset is on.

Each autodialer level runs one more call at the same time: level 1 one call, level 2 two, and so on,
but never on more than every line you own but one (one line stays yours). With a single line it
shares it with you, as it always did. The price doubles a level like a line does;
levels 5 and up are not sold on the ground floor and cost three times as much again. After each call the line
it used rests before it dials on it again.

| | Starts at | Motor 1 ($36) | Motor 2 ($90) |
| --- | --- | --- | --- |
| time per digit | 40 frames | 22 | 10 |
| rest after a call | 3 s | 1.7 s | 0.8 s |

The list holds 4 numbers, 8 with the first bigger tray ($48), 12 with the second ($120). It takes
numbers from any book of yours.
Holding Square for a second with the book open empties the whole list. It pays the same fee and
bonus as a call you make yourself.

![The autodialer working three calls](img/books-autodial.png)

## The corp calls you

About a minute in, and then every 3 to 4 minutes, the corp line rings (the lamps flash, the
foot of the screen says who it is). R2 answers it. Your phone never rings during a call of your own, only once you have
hung up and nobody is still being heard; until you answer or it stops, the keypad does not dial. The first call sets a quota of 8 calls per line you own before the
next one. Each quota you meet raises it by 2 calls per line (up to 14 per line), each one you miss
lowers it by 2 again. When it calls again:

(in dollars on the ground floor, and in bigger money above it)

- quota met: you get half the quota in dollars;
- quota missed: you lose a dollar per missing call, never below zero;
- you do not answer within 8 seconds: you lose $3 and it calls back a minute later, the quota
  still standing.

Between calls the corp line says something motivational every 25 seconds or so.

![The corp line ringing](img/books-corp.png)

## The office

START: the floor's books (yours with their progress, for sale with their price, or how many must be done
first), calls, sales and dead numbers, what this desk has earned of what the floor wants, play time or what
you owe, what a transfer pays now, your standing, and the memory card. Select takes you to the transfer and,
once a promotion is on offer, X to the promotion. Triangle turns the musak off and Square shows the how-to-play
card again.

![The office](img/books-office.png)

## The note

When every number in the four residential books has been called, a sticky note turns up in the
book, stuck under the last entry of Pine Ridge, and the news says who left
it: somebody who saw your numbers and wants out too. Dial it by hand (the autodialer cannot read
handwriting). A short call, then "to be continued", then back to the desk. Once the
money is made too, the office offers a promotion.

![The note in the book](img/books-note.png)

![To be continued](img/books-end.png)

## Transfer and promotion

A **transfer** (Select in the office, once this desk has finished a book) keeps you on the floor and gives you a
new desk: the cash, the books, the lines and the autodialer are gone, and you are paid standing for what you have
earned. The office shows how much, before you do it. The numbers are the same, and the dead ones stay crossed out.
Standing buys perks, which are yours for good, and what you do not spend you keep.

![A transfer](img/books-transfer.png)

![Perks](img/books-perks.png)

| Perk | A level does | Levels | First price | Then |
| --- | --- | --- | --- | --- |
| Better rate | every call pays double | many | 10 | times 5 |
| Closer | sales pay double on top | many | 14 | times 5 |
| Head start | cash on a new desk, ten times more a level | many | 6 | times 30 |
| Second line | a new desk has two lines | 1 | 12 | |
| Own autodialer | a new desk has one (needs the second line) | 1 | 25 | |
| Fast talker | a sale's pitch 12% shorter (4 s at level 0, 1.6 s at 5) | 5 | 8 | times 3 |
| Warm voice | pick-up chance +4 points in every book | 5 | 8 | times 3 |
| Bulk buyer | autodialer, motor and tray 10% cheaper | 5 | 8 | times 3 |

A **promotion** moves you up a floor. It is offered when every number of the floor has been called, this desk has
earned what the floor wants ($700 on the ground floor; the office shows both), and you owe nothing. It costs the
desk like a transfer does and pays nothing, but what you earned still counts for the next transfer.

The first one puts you in small business with Main St Shops; Garage Row, Medical Plaza and
Harbor Front are for sale as you finish books there. After each small business book the insider rings
you, with a ring of two short bursts and "The woman from the note" at the foot of the screen. If you let it ring
she tries again later. Each finished book also has a note of hers on its last page, with the number of an
old desk: one of the numbers that clicked, and somebody answers it now. Once all four are done and the money is made the
supervisor rings about a promotion, "Promotion ready" stays under your cash until you take it, and the
office offers the way up to large business: Midtown Towers, then Union Exchange and Northgate
Holdings, few numbers, slow pick-ups, big sales, and a line board that lights for calls that are not
yours. Up there a receptionist sometimes picks up first and puts you through, which rings a while
longer. Its callers are the small business voices for now. There the corp line also names a number
that "expects us. Twice, today.": call it twice before the next corp call and the corp pays the
book's sale bonus on top, and marks the number closed. After large business comes the top
floor, the executives: Corner Offices, The Board and Private Lines. Finish all three, make the money, and the corp
line gives you one more number that is in no book. What happens when you call it is an ending, one of three, and nothing on screen says which;
after it the office starts you again on the ground floor with your standing and perks.

![The promotion](img/books-promo.png)

## Saving

The game saves to the memory card in slot 1 (DIALBOOK). A save from the first version of phone
books loads and keeps its progress: the books it had reached are yours, a bought autodialer is level
1, and the next save writes it in the new format. The pad does not answer while the card is being
written (about four seconds), so it only saves at a natural pause: when a book is finished, when the
corp call ends (answered or missed), when the note turns up and when its call is over, on a
promotion, when you start at a new desk, and when you open the office with START (if the last save is
at least 30 seconds old; the game is paused there). Outside the office a save also waits until your
line is free and the shop and the book are shut. While it writes, the bottom of the screen says
`Saving to card 1. Hands off.` (the office and the promotion screens say it too).

## Numbers in one place

Everything above is in `src/book_sim.cpp`: the book table at the top, the timings and prices under
it, the shop in `ShopPrice`, who rings you and when in `TickIncoming`, the corp in `AnswerCorp`, the floors' money in
`c_floors`, transfers in `Transfer`, the promotion in `Promote` and the perks in `c_perkRules`.
