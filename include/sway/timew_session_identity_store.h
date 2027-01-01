#ifndef SWAY_TIMEW_SESSION_IDENTITY_STORE_H
#define SWAY_TIMEW_SESSION_IDENTITY_STORE_H
#include <stdbool.h>
#include <stddef.h>
#define TW_ID_LEN 32
#define TW_MAX_SESSIONS 64
#define TW_MAX_WINDOWS 512
struct tw_session_row {
	char id[TW_ID_LEN+1];
};
struct tw_window_row {
	char session[TW_ID_LEN+1], name[11], identity[TW_ID_LEN+1];
};
struct tw_identity_store {
	int dirfd, lockfd;
	bool healthy;
	struct tw_session_row sessions[TW_MAX_SESSIONS];
	struct tw_window_row windows[TW_MAX_WINDOWS];
};
bool tw_store_open(struct tw_identity_store *s,const char *dir,const char *app,const char *exe);
void tw_store_close(struct tw_identity_store *s);
bool tw_store_session(struct tw_identity_store *s,const char *id);
bool tw_store_create(struct tw_identity_store *s,char id[TW_ID_LEN+1]);
bool tw_store_delete_session(struct tw_identity_store *s,const char *id);
const char *tw_store_lookup(struct tw_identity_store *s,const char *session,const char *name);
bool tw_store_add(struct tw_identity_store *s,const char *session,const char *name,const char *transfer,
	char identity[TW_ID_LEN+1]);
bool tw_store_delete(struct tw_identity_store *s,const char *session,const char *name);
bool tw_store_name(const char *name);
#endif
