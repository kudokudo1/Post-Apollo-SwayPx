#include "sway/timew_session_identity_store.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(int argc,char **argv){
	assert(argc==2);
	struct tw_identity_store a,b;
	char session[33],first[33],second[33],moved[33],other[33];
	assert(tw_store_open(&a,argv[1],"brave-browser","/fixture/brave"));
	assert(!tw_store_open(&b,argv[1],"brave-browser","/fixture/brave"));
	assert(tw_store_create(&a,session));
	assert(tw_store_add(&a,session,"11",NULL,first));
	assert(tw_store_add(&a,session,"12",NULL,second));
	assert(strcmp(first,second));
	assert(!tw_store_add(&a,session,"11",NULL,other));
	assert(!tw_store_add(&a,session,"13",first,other));
	assert(!tw_store_add(&a,session,"../../fake",NULL,other));
	tw_store_close(&a);
	assert(!tw_store_open(&b,argv[1],"other-browser","/fixture/brave"));
	assert(!tw_store_open(&b,argv[1],"brave-browser","/fixture/other"));
	assert(tw_store_open(&a,argv[1],"brave-browser","/fixture/brave"));
	assert(!strcmp(tw_store_lookup(&a,session,"11"),first));
	assert(!strcmp(tw_store_lookup(&a,session,"12"),second));
	assert(tw_store_delete(&a,session,"11"));
	assert(!tw_store_lookup(&a,session,"11"));
	assert(tw_store_add(&a,session,"21",first,moved)&&!strcmp(moved,first));
	assert(tw_store_add(&a,session,"11",NULL,other)&&strcmp(other,first));
	assert(tw_store_delete(&a,session,"12"));
	tw_store_close(&a);
	assert(tw_store_open(&a,argv[1],"brave-browser","/fixture/brave"));
	assert(!strcmp(tw_store_lookup(&a,session,"21"),first));
	assert(!tw_store_lookup(&a,session,"12"));
	assert(tw_store_delete_session(&a,session));tw_store_close(&a);
	assert(tw_store_open(&a,argv[1],"brave-browser","/fixture/brave"));
	assert(!tw_store_session(&a,session));tw_store_close(&a);
	puts("TIMEW_XX_STORE_PASS exact reopen, transfer, distinct/revoked IDs, wrong owner and duplicate writer refused");
}
