/* The web remote, as the frame's (docs/system.md): http://ADDRESS/ shows the screen, and presses on it are touches. The Mac's
 * previewer (tools/preview/esp_board.py) uses it too:
 *   GET  /                    the page (apps/system/web/index.html)
 *   GET  /cgi-bin/screen      the screen, live: MJPEG
 *   GET  /screen.jpg?N        the screen now; 204: the same as picture N (the header Picture says which each is)
 *   POST /cgi-bin/touch       "down X Y" lines           (Content-Type: application/x-remote-touch)
 *   POST /live                the countdown's live.json  (application/x-remote-live)
 *   POST /app                 an app to change to        (application/x-remote-app): 404 if it isn't here
 *   GET  /status              {"app", "version", "board"}
 * Anyone on the same network can: there's no login (the command `web off`). The Content-Types are so that another site's page
 * can't, through a visitor's browser. */
#pragma once
void web_begin(void);                      /* (once the network's up) */
