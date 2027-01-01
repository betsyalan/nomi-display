#ifndef NOMI_SHELL_UI_H
#define NOMI_SHELL_UI_H

/* Shell launcher/system pages, edges gestures and display wake layer.
   Target UI task only; no APP layer may call or replace these objects. */
void shell_ui_start(void);
void shell_ui_tick(void);

#endif
