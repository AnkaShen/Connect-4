// include the libraries
#include <TimerOne.h>
#include <EEPROM.h>

// define the pins
#define SHIFT_DATA  8
#define SHIFT_CLOCK 7
#define SHIFT_LATCH 6
#define OSC_PIN     3
#define LEFT        4
#define RIGHT       5
#define SELECT      2
#define RESTART     13
#define MODE        9

#define INTERVAL    300000                         // Set speed of interrupting to 300000 microseconds

uint8_t board[8][8];                               // The whole board
uint8_t p1[8][8];                                  // The board for p1
uint8_t p2[8][8];                                  // The board for p2
uint8_t currentColumn = 0;                         // Column currently being selected
uint8_t winningCells[4][2];                        // Array to store the coordinates of the winning cells
bool isMP = true;                                  // Multiplayer or singleplayer
bool isP1Turn = true;                              // Flag to track whose turn it is
unsigned long startTime = 0;                       // Start time for debouncing
const unsigned long delayInterval = 150;           // Delay for debouncing

volatile char msg[] = "PLAYER 1 WINS! ";           // The message to print
volatile uint8_t msgLength = sizeof(msg)-1;        // -1 because C++ adds a null at the end for null termination
volatile uint8_t index = 0;                        // The index of the message
volatile uint16_t baseAddress = msg[index] << 3;   // The base address of the message

void setup() {
 // Define the pins
 pinMode(SHIFT_DATA,  OUTPUT);
 pinMode(SHIFT_CLOCK, OUTPUT);
 pinMode(SHIFT_LATCH, OUTPUT);
 pinMode(OSC_PIN, INPUT);
 pinMode(LEFT, INPUT_PULLUP);
 pinMode(RIGHT, INPUT_PULLUP);
 pinMode(SELECT, INPUT_PULLUP);
 pinMode(MODE, INPUT_PULLUP);

 Timer1.initialize(INTERVAL);                     // Interrupt every INTERVAL amount of time
 Timer1.attachInterrupt(ISR_NextChar);            // For text
}

void runGame() {                                   // Run the game
 // After start/restart, change the mode according to the switch
 if (digitalRead(MODE) == HIGH) {
   isMP = true;
   Serial.println("multiplayer");
 } else {
   isMP = false;
   Serial.println("singleplayer");
 }

 while (true) {
   // Update the combined board from p1 and p2
   for (uint8_t i = 0; i < 8; i++) {
     for (uint8_t j = 0; j < 8; j++) {
       board[i][j] = p1[i][j] | p2[i][j];
     }
   }

   // Handle the clock signal for the selected column
   handle555();

   // Handle button inputs
   if (isMP == true) {
     handleButtonsMP();
   } else {
     handleButtonsSP();
   }
   displayBoard(p2);                       // Display p2's board to be dimmer than p1's for distinguishing
   displayBoard();                         // Display p1's board to be brighter than p2's for distinguishing

   // Check for a winner
   if (checkWinner(p1)) {
     highlightWinningCells();
     displayChar();
   } else if (checkWinner(p2)) {
     msg[7] = '2';
     highlightWinningCells();
     displayChar();
   }
 }
}

void ISR_NextChar(){                                            // Switch frames for the winner message
 index = (index == msgLength ? 0 : index + 1);                 // Go to next character, if out of bounds then go back to 0
 baseAddress = msg[index] << 3;
}

void displayChar(){
 while(1){                                                                   // Loop forever
   for (uint8_t row = 0; row < 8; row++){
     digitalWrite(SHIFT_LATCH, LOW);                                         // Pull the latch low
     shiftOut(SHIFT_DATA, SHIFT_CLOCK, LSBFIRST, EEPROM[baseAddress + row]); // Get the column from EEPROM
     shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 1 << (7 - row));            // 7-row so it isn't upside-down
     digitalWrite(SHIFT_LATCH, HIGH);                                        // Pull the latch low
   }
   if (digitalRead(RESTART) == HIGH){
     clearBoard();
     break;
   }
 }
}

void singleLED(uint8_t col, uint8_t row) {                      // Turn on an LED
 digitalWrite(SHIFT_LATCH, LOW);
 shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 1 << (7-col));
 shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 1 << row);
 digitalWrite(SHIFT_LATCH, HIGH);
}

void displayBoard(uint8_t board[8][8]) {                        // Display P2's tokens
 for (uint8_t row = 0; row < 8; row++) {
   uint8_t rowValue = (1 << row);
   uint8_t colValue = 0;
   for (uint8_t col = 0; col < 8; col++) {
     if (board[row][col]) {
       colValue |= (1 << (7-col));
     }
   }
  
   digitalWrite(SHIFT_LATCH, LOW);
   shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, colValue);
   shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, rowValue);
   digitalWrite(SHIFT_LATCH, HIGH);
 }
}

void displayBoard() {                                           // Display P1's tokens
 for (uint8_t row = 0; row < 8; row++) {
   uint8_t rowValue = (1 << row);
   uint8_t colValue = 0;
   for (uint8_t col = 0; col < 8; col++) {
     if (p1[row][col]) {
       colValue |= (1 << (7-col));
     }
   }

   digitalWrite(SHIFT_LATCH, LOW);
   shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, colValue);
   shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, rowValue);
   digitalWrite(SHIFT_LATCH, HIGH);

   delayMicroseconds(1700);                                    // Delay to make P2's tokens dimmer
 }
}

void selectP1(uint8_t column) {                                 // P1's selection
 for (uint8_t i = 0; i < 7; i++) {
   if (board[i][column] == 0) {
     p1[i][column] = 1;
     board[i][column] = 1;
     break;
   }
 }
}

void selectP2(uint8_t column) {                                 // P2's selection
 for (uint8_t i = 0; i < 7; i++) {
   if (board[i][column] == 0) {
     p2[i][column] = 1;
     board[i][column] = 1;
     break;
   }
 }
}

void selectBot() {                                      //Bot's selection
 // Check if the computer can complete 4 in a row
 for (uint8_t col = 0; col < 8; col++) {
   if (canCompleteFour(p2, col)) {
     dropToken(p2, col);
     return;
   }
 }

 // Check if the computer needs to block the player's 3 in a row
 for (uint8_t col = 0; col < 8; col++) {
   if (canCompleteFour(p1, col)) {
     dropToken(p2, col);
     return;
   }
 }

 // Otherwise, play a random valid move
 while (true) {
   uint8_t randomCol = random(0, 8);
   if (dropToken(p2, randomCol)) {
     return;
   }
 }
}

void handleButtonsMP() {                                            // Debounce the buttons for multiplayer mode
 static bool selectPressed = true;                                 // Check if the button is first pressed
 static bool restartPressed = false;                               // Track RESTART button

 if (millis() - startTime > delayInterval) {                       // Checking if button is still pressed
   // Check LEFT button
   if (digitalRead(LEFT) == LOW) {
     currentColumn = (currentColumn == 0) ? 7 : currentColumn - 1;
     startTime = millis();
   }

   // Check RIGHT button
   if (digitalRead(RIGHT) == LOW) {
     currentColumn = (currentColumn == 7) ? 0 : currentColumn + 1;
     startTime = millis();
   }

   // Check SELECT button
   if (digitalRead(SELECT) == LOW && !selectPressed) {
     selectPressed = true;
     if (isP1Turn) {
       selectP1(currentColumn);
     } else {
       selectP2(currentColumn);
     }
     isP1Turn = !isP1Turn;                                         // Switch turns
     startTime = millis();
   } else if (digitalRead(SELECT) == HIGH) {
     selectPressed = false;
   }

   // Check RESTART button
   if (digitalRead(RESTART) == LOW && !restartPressed) {
     restartPressed = true;
     clearBoard();
     startTime = millis();
     currentColumn=0;
   } else if (digitalRead(RESTART) == HIGH) {
     restartPressed = false;
   }
 }
}

void handleButtonsSP() {                                            // Debounce the buttons for multiplayer mode
 static bool selectPressed = true;                                 // Check if the button is first pressed
 static bool botMovePending = false;                               // Track if the bot's move is pending
 static bool restartPressed = false;                               // Track RESTART button

 if (millis() - startTime > delayInterval) {                       // Checking if button is still pressed
   // Check LEFT button
   if (digitalRead(LEFT) == LOW) {
     currentColumn = (currentColumn == 0) ? 7 : currentColumn - 1;
     startTime = millis();
   }

   // Check RIGHT button
   if (digitalRead(RIGHT) == LOW) {
     currentColumn = (currentColumn == 7) ? 0 : currentColumn + 1;
     startTime = millis();
   }

   // Check SELECT button
   if (digitalRead(SELECT) == LOW && !selectPressed) {
     selectPressed = true;

     if (!botMovePending) {
       // Player's move
       selectP1(currentColumn);
       isP1Turn = false;                                           // Switch to bot's turn
       botMovePending = true;                                      // Set flag to wait for bot's move
     } else {
       // Bot's move
       selectBot();
       isP1Turn = true;                                            // Switch back to player's turn
       botMovePending = false;                                     // Bot move is not pending
     }
     startTime = millis();
   } else if (digitalRead(SELECT) == HIGH) {
     selectPressed = false;
   }

   // Check RESTART button
   if (digitalRead(RESTART) == LOW && !restartPressed) {
     restartPressed = true;
     clearBoard();
     startTime = millis();
     currentColumn=0;
   } else if (digitalRead(RESTART) == HIGH) {
     restartPressed = false;
   }
 }
}

bool canCompleteFour(uint8_t playerBoard[8][8], uint8_t col) {        // Checking if a column can complete 4 in a row
 for (uint8_t row = 0; row < 7; row++) {
   if (board[row][col] == 0) {                                       // Empty space
     // Temporarily place a token in this position
     playerBoard[row][col] = 1;

     // Check for 4 in a row
     bool result = checkWinner(playerBoard);

     // Remove the temporary token
     playerBoard[row][col] = 0;

     if (result) {
       return true;
     }
     break;                                                          // No need to check further rows in this column
   }
 }
 return false;
}

bool dropToken(uint8_t playerBoard[8][8], uint8_t col) {              // Dropping a token in a column
 for (uint8_t row = 0; row < 7; row++) {
   if (board[row][col] == 0) {
     playerBoard[row][col] = 1;
     board[row][col] = 1;
     return true;
   }
 }
 return false;                                                       // Column is full
}

bool checkWinner(uint8_t playerBoard[8][8]) {                         //Check if someone has won
 // Check rows for 4 in a row
 for (uint8_t row = 0; row < 8; row++) {
   for (uint8_t col = 0; col < 5; col++) {
     if (playerBoard[row][col] && playerBoard[row][col + 1] &&
         playerBoard[row][col + 2] && playerBoard[row][col + 3]) {
       winningCells[0][0] = row; winningCells[0][1] = col;
       winningCells[1][0] = row; winningCells[1][1] = col + 1;
       winningCells[2][0] = row; winningCells[2][1] = col + 2;
       winningCells[3][0] = row; winningCells[3][1] = col + 3;
       return true;
     }
   }
 }

 // Check columns for 4 in a row
 for (uint8_t col = 0; col < 8; col++) {
   for (uint8_t row = 0; row < 5; row++) {
     if (playerBoard[row][col] && playerBoard[row + 1][col] &&
         playerBoard[row + 2][col] && playerBoard[row + 3][col]) {
       winningCells[0][0] = row; winningCells[0][1] = col;
       winningCells[1][0] = row + 1; winningCells[1][1] = col;
       winningCells[2][0] = row + 2; winningCells[2][1] = col;
       winningCells[3][0] = row + 3; winningCells[3][1] = col;
       return true;
     }
   }
 }

 // Check diagonals (major)
 for (uint8_t row = 0; row < 5; row++) {
   for (uint8_t col = 0; col < 5; col++) {
     if (playerBoard[row][col] && playerBoard[row + 1][col + 1] &&
         playerBoard[row + 2][col + 2] && playerBoard[row + 3][col + 3]) {
       winningCells[0][0] = row; winningCells[0][1] = col;
       winningCells[1][0] = row + 1; winningCells[1][1] = col + 1;
       winningCells[2][0] = row + 2; winningCells[2][1] = col + 2;
       winningCells[3][0] = row + 3; winningCells[3][1] = col + 3;
       return true;
     }
   }
 }

 // Check diagonals (minor)
 for (uint8_t row = 3; row < 8; row++) {
   for (uint8_t col = 0; col < 5; col++) {
     if (playerBoard[row][col] && playerBoard[row - 1][col + 1] &&
         playerBoard[row - 2][col + 2] && playerBoard[row - 3][col + 3]) {
       winningCells[0][0] = row; winningCells[0][1] = col;
       winningCells[1][0] = row - 1; winningCells[1][1] = col + 1;
       winningCells[2][0] = row - 2; winningCells[2][1] = col + 2;
       winningCells[3][0] = row - 3; winningCells[3][1] = col + 3;
       return true;
     }
   }
 }

 return false;                                                                   // No winner found
}

void highlightWinningCells() {                                                    // Display winning connection
 unsigned long highlightStart = millis();

 while (millis() - highlightStart < 2000) { // Loop for 2 seconds
   for (uint8_t i = 0; i < 4; i++) {
     digitalWrite(SHIFT_LATCH, LOW);
     shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 1 << (7 - winningCells[i][1])); // Set the column
     shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 1 << winningCells[i][0]);       // Set the row
     digitalWrite(SHIFT_LATCH, HIGH);
   }
 }

 // Clear the display after the highlight duration
 digitalWrite(SHIFT_LATCH, LOW);
 shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 0);
 shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 0);
 digitalWrite(SHIFT_LATCH, HIGH);
}

void handle555() {                                            // Input from 555
 static uint8_t ledState = 0;                                // 0: off, 1: on

 // Read the current state of the clock pin
 bool lastClockState = LOW;
 bool currentClockState = digitalRead(OSC_PIN);

 // Detect a rising edge (transition from LOW to HIGH)
 if (lastClockState == LOW && currentClockState == HIGH) {
   // Toggle the LED state
   bool lastClockState = digitalRead(OSC_PIN);
   ledState = !ledState;

   // Update the selected column's empty squares
   for (uint8_t row = 0; row < 8; row++) {
     if (board[row][currentColumn] == 0) {                   // Empty square
       if (ledState) {
         singleLED(currentColumn, row);                      // Turn on the LED
       } else {
         // Clear the display (turn off all LEDs)
         digitalWrite(SHIFT_LATCH, LOW);
         shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 0);
         shiftOut(SHIFT_DATA, SHIFT_CLOCK, MSBFIRST, 0);
         digitalWrite(SHIFT_LATCH, HIGH);
       }
     }
   }
 }

 lastClockState = currentClockState;                         // Update the last clock state
}

void clearBoard(){                                            // Clear and reset the board
 for (uint8_t row = 0; row < 8; row++){
   for (uint8_t col = 0; col < 8; col++){
     board[row][col] = 0;
     p1[row][col] = 0;
     p2[row][col] = 0;
   }
 }
 isP1Turn = true;                                            // Restart and let P1 go first
}

void loop() {
 runGame();                                                  // Run the actual game
}
