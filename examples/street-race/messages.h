// What the race says, in the game's own style. Where that doesn't work it's said in a corner message of Kerosene's instead.
#pragma once

namespace messages {
void tick(double seconds);
void task(const char* text);      // the line at the bottom that says what to do. The same again is free: call it every tick
void taskDone();
void say(const char* text);       // a line of speech
void news(const char* text);      // a short line of news
void help(const char* text);      // the box in the corner
void askAgain();                  // two buttons after the race: again, or close
int answer();                     // 0 nothing yet, 1 again, 2 close
void hide();
bool gameHasTask();               // the game shows an objective of its own: a mission is on
}  // namespace messages
