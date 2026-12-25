/* The services of CFW that the app uses, on the host. Folders are the ones of the test. */
#ifndef FAKE_CFW_H
#define FAKE_CFW_H
extern char fake_folder[3][400];   /* CFW_DATA, CFW_ASSET, CFW_USB */
extern volatile int fake_cancelled;
#endif
