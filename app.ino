/***************************************************************************/
/* Ported chess program to Arduino UNO by rom3                             */
/* Based on:         micro-Max,       version 4.8                          */
/* A chess program smaller than 2KB (of non-blank source), by H.G. Muller  */
/* + 16x2 LCD, 3x4 keypad, custom move glyphs, capture tracker,            */
/*   and scrolling ASCII board view (centered 8 cols, 2 ranks at a time)   */
/***************************************************************************/

#include <LiquidCrystal.h>
#include <Keypad.h>
#include <avr/pgmspace.h>

LiquidCrystal lcd(12, 11, 5, 4, 3, 2);

/* ---- 3x4 keypad ---- */
const byte KP_ROWS = 4;
const byte KP_COLS = 3;
char kpKeys[KP_ROWS][KP_COLS] = {
  {'1','2','3'},
  {'4','5','6'},
  {'7','8','9'},
  {'*','0','#'}
};
byte kpRowPins[KP_ROWS] = {6, 7, 8, 9};
byte kpColPins[KP_COLS] = {10, A0, A1};
Keypad keypad = Keypad(makeKeymap(kpKeys), kpRowPins, kpColPins, KP_ROWS, KP_COLS);

#define W while
#define M 0x88
#define S 128
#define I 8000

/* ---- Custom LCD glyphs for move history (5x8 each) ---- */
/* Slot 0=pawn, 1=knight, 2=bishop, 3=rook, 4=queen, 5=king */
const byte PROGMEM glyphs[6][8] = {
  {0b00000, 0b00100, 0b01110, 0b00100, 0b01110, 0b01110, 0b11111, 0b00000},  /* pawn */
  {0b00000, 0b01100, 0b11110, 0b01110, 0b00110, 0b01110, 0b11111, 0b00000},  /* knight */
  {0b00100, 0b01010, 0b01110, 0b01010, 0b01110, 0b01110, 0b11111, 0b00000},  /* bishop */
  {0b10101, 0b11111, 0b01110, 0b01110, 0b01110, 0b01110, 0b11111, 0b00000},  /* rook */
  {0b10101, 0b11111, 0b01110, 0b11111, 0b01110, 0b01110, 0b11111, 0b00000},  /* queen */
  {0b00100, 0b01110, 0b00100, 0b01110, 0b01110, 0b01110, 0b11111, 0b00000}   /* king */
};

byte glyphSlot(byte type) {
  switch (type & 7) {
    case 2: return 0;
    case 3: return 1;
    case 4: return 5;
    case 5: return 2;
    case 6: return 3;
    case 7: return 4;
  }
  return ' ';
}

#define MYRAND_MAX 65535
long  N, T;
short Q, O, K, R, k=16;
char *p, c[5], Z;

char L,
w[]={0,2,2,7,-1,8,12,23},
o[]={-16,-15,-17,0,1,16,0,1,16,15,17,0,14,18,31,33,0,
     7,-1,11,6,8,3,6,
     6,3,5,7,4,5,3,6};

char b[]={
  22, 19, 21, 23, 20, 21, 19, 22, 28, 21, 16, 13, 12, 13, 16, 21,
  18, 18, 18, 18, 18, 18, 18, 18, 22, 15, 10,  7,  6,  7, 10, 15,
   0,  0,  0,  0,  0,  0,  0,  0, 18, 11,  6,  3,  2,  3,  6, 11,
   0,  0,  0,  0,  0,  0,  0,  0, 16,  9,  4,  1,  0,  1,  4,  9,
   0,  0,  0,  0,  0,  0,  0,  0, 16,  9,  4,  1,  0,  1,  4,  9,
   0,  0,  0,  0,  0,  0,  0,  0, 18, 11,  6,  3,  2,  3,  6, 11,
   9,  9,  9,  9,  9,  9,  9,  9, 22, 15, 10,  7,  6,  7, 10, 15,
  14, 11, 13, 15, 12, 13, 11, 14, 28, 21, 16, 13, 12, 13, 16, 21, 0
};

char bk[16*8+1];

unsigned int seed=0;
uint32_t  byteBoard[8];

char sym[17] = {".?pnkbrq?P?NKBRQ"};
int mn=1;
char lastH[5], lastM[5];
byte lastHPiece = 0, lastMPiece = 0;

/* ---- Capture tracking ---- */
byte capByWhite[16];
byte capByBlack[16];
byte capByWhiteN = 0, capByBlackN = 0;
byte thisTurnHCapt = 0, thisTurnMCapt = 0;
bool recordCaptures = false;

/* ---- Board view state ---- */
/* boardTopRank = the rank shown on LCD line 0 (line 1 shows rank-1).
 * Range: 8 down to 2. 7 pages total: 8/7, 7/6, 6/5, 5/4, 4/3, 3/2, 2/1. */
byte boardTopRank = 8;
bool inBoardView = false;

/* ---- LCD helpers ---- */
void lcdClearLine(byte row) {
  lcd.setCursor(0, row);
  for (byte i = 0; i < 16; i++) lcd.print(' ');
}

void lcdStatusF(const __FlashStringHelper* s) {
  lcdClearLine(0);
  lcd.setCursor(0, 0);
  lcd.print(s);
}

void lcdMoves() {
  lcd.setCursor(0, 1);
  int n = mn - 1;
  lcd.print(n);
  lcd.print('.');
  byte numLen = n >= 100 ? 3 : n >= 10 ? 2 : 1;
  byte total = numLen + 1;

  if (lastHPiece) { lcd.write(glyphSlot(lastHPiece)); total++; }
  lcd.print(lastH); total += 4;
  lcd.print(' '); total++;
  if (lastMPiece) { lcd.write(glyphSlot(lastMPiece)); total++; }
  lcd.print(lastM); total += 4;

  while (total < 16) { lcd.print(' '); total++; }
}

void showCaptureFlash() {
  lcdClearLine(0);
  lcd.setCursor(0, 0);
  lcd.print(F("You took: "));
  if (thisTurnHCapt) lcd.write(glyphSlot(thisTurnHCapt));
  else lcd.print('-');

  lcdClearLine(1);
  lcd.setCursor(0, 1);
  lcd.print(F("CPU took: "));
  if (thisTurnMCapt) lcd.write(glyphSlot(thisTurnMCapt));
  else lcd.print('-');

  delay(1200);
}

/* ---- Board view rendering ----
 * 8 columns wide, centered (cols 4..11). Line 0 = boardTopRank, line 1 = below.
 * Layout: "  N XXXXXXXX N  "  (rank labels on both sides)
 * Pieces: uppercase = white, lowercase = black, '.' = empty.
 */
void renderRankLine(byte row, byte rankNum) {
  lcd.setCursor(0, row);
  lcd.print(F("  "));
  lcd.print(rankNum);
  lcd.print(' ');
  byte rowIdx = (8 - rankNum) * 16;
  for (byte f = 0; f < 8; f++) {
    char ch = sym[b[rowIdx + f] & 15];
    if (ch == '?') ch = '.';
    lcd.print(ch);
  }
  lcd.print(' ');
  lcd.print(rankNum);
  lcd.print(F("  "));
}

void renderBoardView() {
  renderRankLine(0, boardTopRank);
  renderRankLine(1, boardTopRank - 1);
}

/* Quickly flash the board for ~2s focused on a given destination square.
 * Picks the page where rankDest is one of the two visible ranks. */
void flashBoardAt(byte destSquare) {
  /* destSquare encodes rank as ((dest >> 4) & 7), 0=rank 8, 7=rank 1 */
  byte destRank = 8 - ((destSquare >> 4) & 7);   /* 1..8 in chess terms */
  /* Pick boardTopRank so destRank is visible (top or bottom of the page). */
  if (destRank == 8) boardTopRank = 8;
  else               boardTopRank = destRank + 1;
  if (boardTopRank > 8) boardTopRank = 8;
  if (boardTopRank < 2) boardTopRank = 2;
  renderBoardView();
  delay(2000);
}

/* ---- Keypad input ----
 * Reads a 4-digit move from keypad in status view. If the first key pressed
 * is '0' we toggle to board view and consume scroll keys until '0' or 1-8.
 * Returns when c[] has been filled with a parsed move.
 */
void getKeypadMove() {
  byte pos = 0;
  char buf[4] = {0, 0, 0, 0};
  bool started = false;

  for (;;) {
    char key = keypad.getKey();
    if (!key) continue;

    /* '0' always toggles board view, regardless of whether a move is being typed */
    if (key == '0') {
      if (inBoardView) {
        /* Exit board view; restore whatever was on screen before */
        inBoardView = false;
        if (started) {
          /* Re-render "Move: <partial>" with the in-progress buffer */
          lcdStatusF(F("Move: "));
          for (byte i = 0; i < pos; i++) {
            lcd.setCursor(6 + i, 0);
            if ((i & 1) == 0) lcd.print((char)('a' + (buf[i] - '1')));
            else              lcd.print(buf[i]);
          }
          if (mn > 1) lcdMoves(); else lcdClearLine(1);
        } else {
          lcdStatusF(F("Your turn"));
          if (mn > 1) lcdMoves(); else lcdClearLine(1);
        }
      } else {
        /* Enter board view (preserves pos/buf as locals) */
        inBoardView = true;
        boardTopRank = 8;
        renderBoardView();
      }
      continue;
    }

    /* In board view: '*' and '#' scroll; digits 1-8 exit and append */
    if (inBoardView) {
      if (key == '*') {
        if (boardTopRank > 2) boardTopRank--;
        else boardTopRank = 8;
        renderBoardView();
        continue;
      }
      if (key == '#') {
        if (boardTopRank < 8) boardTopRank++;
        else boardTopRank = 2;
        renderBoardView();
        continue;
      }
      if (key >= '1' && key <= '8') {
        /* Exit board view, restore move-entry display, then fall through */
        inBoardView = false;
        lcdStatusF(F("Move: "));
        for (byte i = 0; i < pos; i++) {
          lcd.setCursor(6 + i, 0);
          if ((i & 1) == 0) lcd.print((char)('a' + (buf[i] - '1')));
          else              lcd.print(buf[i]);
        }
        if (mn > 1) lcdMoves(); else lcdClearLine(1);
        started = true;
        /* fall through to digit handling below */
      } else {
        continue;                              /* ignore '9' etc. */
      }
    }

    /* Status view: first key flips us into "typing" state */
    if (!started) {
      lcdStatusF(F("Move: "));
      if (mn > 1) lcdMoves(); else lcdClearLine(1);
      started = true;
    }

    if (key == '*') {                          /* backspace */
      if (pos > 0) {
        pos--;
        buf[pos] = 0;
        lcd.setCursor(6 + pos, 0);
        lcd.print(' ');
      }
      continue;
    }

    if (key == '#') {                          /* clear all */
      pos = 0;
      buf[0] = buf[1] = buf[2] = buf[3] = 0;
      lcd.setCursor(6, 0);
      lcd.print(F("    "));
      continue;
    }

    if (key < '1' || key > '8') continue;      /* should already be filtered */

    buf[pos] = key;
    lcd.setCursor(6 + pos, 0);
    if ((pos & 1) == 0) lcd.print((char)('a' + (key - '1')));
    else                lcd.print(key);
    pos++;

    if (pos == 4) break;                       /* auto-submit */
  }

  c[0] = 'a' + (buf[0] - '1');
  c[1] = buf[1];
  c[2] = 'a' + (buf[2] - '1');
  c[3] = buf[3];
  c[4] = 0;
}

void setup() {
  Serial.begin(9600);
  Serial.println(F("*** MicroMaxChess ***"));
  Serial.println(F("Keypad: 1-8=files a-h, *=back, #=clear, 0=board view"));
  lastH[0] = 0;
  lastM[0] = 0;

  lcd.begin(16, 2);

  /* Load 6 piece glyphs from PROGMEM into CGRAM slots 0..5 */
  for (byte i = 0; i < 6; i++) {
    byte buf[8];
    for (byte j = 0; j < 8; j++) buf[j] = pgm_read_byte(&glyphs[i][j]);
    lcd.createChar(i, buf);
  }
  lcd.clear();

  lcdStatusF(F("MicroMaxChess"));
  lcd.setCursor(0, 1);
  lcd.print(F("0=board view"));

  serialBoard();
}

void loop() {
  int r;
  thisTurnHCapt = 0;
  thisTurnMCapt = 0;

  getKeypadMove();

  Serial.print(mn);
  Serial.print(F(". "));
  Serial.print(c);
  Serial.print(F(" Think "));

  lcdStatusF(F("Thinking..."));

  K = *c - 16 * c[1] + 799, L = c[2] - 16 * c[3] + 799;
  N = 0;
  T = 0x3F;
  bkp();
  recordCaptures = true;
  r = D(-I, I, Q, O, 1, 3);
  if ( !(r > -I + 1) ) {
    Serial.println(F("Lose "));
    lcdStatusF(F("You lose!"));
    lcdClearLine(1);
    gameOver();
  }
  if (k == 0x10) {
    Serial.println(F("No valid move"));
    lcdStatusF(F("Invalid move"));
    lcd.setCursor(0, 1);
    lcd.print(F("Try again       "));
    delay(1500);
    return;
  }

  lastHPiece = b[L] & 7;
  strcpy(lastH, c);

  mn++;

  K = I;
  N = 0;
  T = 0x3F;
  recordCaptures = true;
  r = D(-I, I, Q, O, 1, 3);
  if ( !(r > -I + 1) ) {
    Serial.println(F("Lose*"));
    lcdStatusF(F("CPU resigns!"));
    lcdClearLine(1);
    gameOver();
  }

  /* engine wrote CPU's move into c[]; remember its destination + piece */
  short Lcpu = c[2] - 16 * c[3] + 799;
  lastMPiece = b[Lcpu] & 7;
  strcpy(lastM, c);

  recordCaptures = false;
  r = D(-I, I, Q, O, 1, 3);
  if ( !(r > -I + 1) ) {
    Serial.println(lastM);
    lcdStatusF(F("Checkmate!"));
    lcdMoves();
    serialBoard();
    serialCaptures();
    gameOver();
  }
  Serial.println(lastM);
  serialBoard();
  serialCaptures();

  /* 1) Capture flash (if anything was taken) */
  if (thisTurnHCapt || thisTurnMCapt) {
    showCaptureFlash();
  }

  /* 2) Auto board flash centered on CPU's destination square */
  flashBoardAt(Lcpu);

  /* 3) Back to status */
  inBoardView = false;
  lcdStatusF(F("Your turn"));
  lcdMoves();
}

void serialCaptures() {
  Serial.print(F("Taken by you: "));
  for (byte i = 0; i < capByWhiteN; i++) Serial.print(sym[capByWhite[i] & 15]);
  Serial.println();
  Serial.print(F("Taken by CPU: "));
  for (byte i = 0; i < capByBlackN; i++) Serial.print(sym[capByBlack[i] & 15]);
  Serial.println();
}

unsigned short myrand(void) {
  unsigned short r = (unsigned short)(seed % MYRAND_MAX);
  return r = ((r << 11) + (r << 7) + r) >> 1;
}

short D(short q, short l, short e, unsigned char E, unsigned char z, unsigned char n) {
  short m, v, i, P, V, s;
  unsigned char t, p, u, x, y, X, Y, H, B, j, d, h, F, G, C;
  signed char r;
  if (++Z > 30) {
    --Z; return e;
  }
  q--;
  k ^= 24;
  d = Y = 0;
  X = myrand() & ~M;
  W(d++ < n || d < 3 ||
    z & K == I && (N < T & d < 98 ||
                   (K = X, L = Y & ~M, d = 3)))
  { x = B = X;
    h = Y & S;
    P = d < 3 ? I : D(-l, 1 - l, -e, S, 0, d - 3);
    m = -P < l | R > 35 ? d > 2 ? -I : e : -P;
    ++N;
    do {
      u = b[x];
      if (u & k) {
        r = p = u & 7;
        j = o[p + 16];
        W(r = p > 2 & r < 0 ? -r : -o[++j])
        { A:
          y = x; F = G = S;
          do {
            H = y = h ? Y ^ h : y + r;
            if (y & M)break;
            m = E - S & b[E] && y - E < 2 & E - y < 2 ? I : m;
            if (p < 3 & y == E)H ^= 16;
            t = b[H]; if (t & k | p < 3 & !(y - x & 7) - !t)break;
            i = 37 * w[t & 7] + (t & 192);
            m = i < 0 ? I : m;
            if (m >= l & d > 1)goto C;
            v = d - 1 ? e : i - p;
            if (d - !t > 1)
            { v = p < 6 ? b[x + 8] - b[y + 8] : 0;
              b[G] = b[H] = b[x] = 0; b[y] = u | 32;
              if (!(G & M))b[F] = k + 6, v += 50;
              v -= p - 4 | R > 29 ? 0 : 20;
              if (p < 3)
              { v -= 9 * ((x - 2 & M || b[x - 2] - u) +
                          (x + 2 & M || b[x + 2] - u) - 1
                          + (b[x ^ 16] == k + 36))
                     - (R >> 2);
                V = y + r + 1 & S ? 647 - p : 2 * (u & y + 16 & 32);
                b[y] += V; i += V;
              }
              v += e + i; V = m > q ? m : q;
              C = d - 1 - (d > 5 & p > 2 & !t & !h);
              C = R > 29 | d < 3 | P - I ? C : d;
              do
                s = C > 2 | v > V ? -D(-l, -V, -v,
                                       F, 0, C) : v;
              W(s > q&++C < d); v = s;
              if (z && K - I && v + I && x == K & y == L)
              {
                /* Capture hook */
                if (recordCaptures && t) {
                  if (k & 8) {
                    if (capByWhiteN < 16) capByWhite[capByWhiteN++] = t;
                    thisTurnHCapt = t & 7;
                  } else {
                    if (capByBlackN < 16) capByBlack[capByBlackN++] = t;
                    thisTurnMCapt = t & 7;
                  }
                }
                Q = -e - i; O = F;
                R += i >> 7; --Z; return l;
              }
              b[G] = k + 6; b[F] = b[y] = 0; b[x] = u; b[H] = t;
            }
            if (v > m)
              m = v, X = x, Y = y | S & F;
            if (h) {
              h = 0;
              goto A;
            }
            if (x + r - y | u & 32 |
                p > 2 & (p - 4 | j - 7 ||
                         b[G = x + 3 ^ r >> 1 & 7] - k - 6
                         || b[G ^ 1] | b[G ^ 2])
               )t += p < 5;
            else F = y;
          } W(!t);
        }
      }
    } W((x = x + 9 & ~M) - B);
C: if (m > I - M | m < M - I)d = 98;
    m = m + I | P == I ? m : 0;
    if (z && d > 2)
    { *c = 'a' + (X & 7); c[1] = '8' - (X >> 4); c[2] = 'a' + (Y & 7); c[3] = '8' - (Y >> 4 & 7); c[4] = 0;
      char buff[150];
    }
  }
  k ^= 24;
  --Z; return m += m < e;
}
void gameOver() {
  for (;;);
}
void bkp() {
  for (int i = 0; i < 16 * 8 + 1; i++) {
    bk[i] = b[i];
  }
}
void serialBoard(){
  Serial.println(F("  +-----------------+"));
  for(int i=0; i<8; i++){
        Serial.print(' ');
        Serial.print(8-i);
        Serial.print(F("| "));
        for(int j=0; j<8; j++){
            char c = sym[b[16*i+j]&15];
            Serial.print(c);
            Serial.print(' ');
        }
        Serial.println('|');
  }
  Serial.println(F("  +-----------------+"));
  Serial.println(F("   a b c d e f g h"));
}
