/* Owner-local persistence of opaque window identity only. No placement state. */
#include "sway/timew_session_identity_store.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>

static bool token(const char *v) {
	return v && strlen(v)==TW_ID_LEN && strspn(v,"0123456789abcdef")==TW_ID_LEN;
}
bool tw_store_name(const char *v) {
	if (!v || !*v || *v=='0' || strlen(v)>10 || strspn(v,"0123456789")!=strlen(v)) return false;
	return strtoull(v,NULL,10)<=2147483647ULL;
}
static bool random_id(char id[TW_ID_LEN+1]) {
	unsigned char bytes[16]; size_t got=0;
	int fd=open("/dev/urandom",O_RDONLY|O_CLOEXEC);
	if(fd<0)return false;
	while(got<sizeof(bytes)) {
		ssize_t n=read(fd,bytes+got,sizeof(bytes)-got);
		if(n<0&&errno==EINTR)continue;
		if(n<=0){close(fd);return false;}
		got+=(size_t)n;
	}
	close(fd);
	for(size_t i=0;i<sizeof(bytes);i++)snprintf(id+2*i,3,"%02x",bytes[i]);
	return true;
}
static bool private_fd(int fd,bool directory) {
	struct stat st;
	return fd>=0&&fstat(fd,&st)==0&&st.st_uid==geteuid()&&
		(st.st_mode&077)==0&&(directory?S_ISDIR(st.st_mode):S_ISREG(st.st_mode))&&
		(directory||st.st_nlink==1);
}
static bool write_state(struct tw_identity_store *s) {
	if(!s->healthy)return false;
	char temp[64],rnd[TW_ID_LEN+1];
	if(!random_id(rnd))goto fail;
	snprintf(temp,sizeof(temp),".identity-%s.tmp",rnd);
	int fd=openat(s->dirfd,temp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
	if(fd<0)goto fail;
	FILE *f=fdopen(fd,"w");
	if(!f){close(fd);unlinkat(s->dirfd,temp,0);goto fail;}
	bool ok=fprintf(f,"TIMEW-XX-1\n")>0;
	for(size_t i=0;i<TW_MAX_SESSIONS&&ok;i++)
		if(s->sessions[i].id[0])ok=fprintf(f,"S %s\n",s->sessions[i].id)>0;
	for(size_t i=0;i<TW_MAX_WINDOWS&&ok;i++){
		struct tw_window_row *w=&s->windows[i];
		if(w->identity[0])ok=fprintf(f,"W %s %s %s\n",w->session,w->name,w->identity)>0;
	}
	if(fflush(f)||fsync(fd))ok=false;
	if(fclose(f))ok=false;
	if(ok&&renameat(s->dirfd,temp,s->dirfd,"identity-v1") ==0&&fsync(s->dirfd)==0)return true;
	unlinkat(s->dirfd,temp,0);
fail:
	s->healthy=false;return false;
}
static bool owner_match(int dirfd,const char *app,const char *exe) {
	if(!app||!exe||!*app||!*exe||strpbrk(app,"\n\r\t ")||strpbrk(exe,"\n\r\t ")||
		strlen(app)>128||strlen(exe)>4096)return false;
	char expected[4300],actual[4300];int len=snprintf(expected,sizeof(expected),"%s\n%s\n",app,exe);
	int fd=openat(dirfd,"owner-v1",O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
	if(!private_fd(fd,false)){if(fd>=0)close(fd);return false;}
	struct stat st;bool ok=fstat(fd,&st)==0;
	if(ok&&st.st_size==0)ok=write(fd,expected,(size_t)len)==len&&fsync(fd)==0&&fsync(dirfd)==0;
	else if(ok)ok=st.st_size==len&&read(fd,actual,(size_t)len)==len&&!memcmp(actual,expected,(size_t)len);
	close(fd);return ok;
}
bool tw_store_session(struct tw_identity_store*s,const char*id) {
	if(!s->healthy||!token(id))return false;
	for(size_t i=0;i<TW_MAX_SESSIONS;i++)if(!strcmp(s->sessions[i].id,id))return true;
	return false;
}
static struct tw_window_row *row(struct tw_identity_store*s,const char*session,const char*name) {
	for(size_t i=0;i<TW_MAX_WINDOWS;i++){struct tw_window_row*w=&s->windows[i];
		if(w->identity[0]&&!strcmp(w->session,session)&&!strcmp(w->name,name))return w;}
	return NULL;
}
static bool used(struct tw_identity_store*s,const char*id) {
	for(size_t i=0;i<TW_MAX_WINDOWS;i++)if(!strcmp(s->windows[i].identity,id))return true;
	return tw_store_session(s,id);
}
bool tw_store_open(struct tw_identity_store*s,const char*dir,const char*app,const char*exe) {
	memset(s,0,sizeof(*s));s->dirfd=s->lockfd=-1;
	if(!dir||*dir!='/')return false;
	s->dirfd=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
	if(!private_fd(s->dirfd,true))goto fail;
	s->lockfd=openat(s->dirfd,"identity.lock",O_RDWR|O_CREAT|O_CLOEXEC|O_NOFOLLOW,0600);
	if(!private_fd(s->lockfd,false)||flock(s->lockfd,LOCK_EX|LOCK_NB)||!owner_match(s->dirfd,app,exe))goto fail;
	int fd=openat(s->dirfd,"identity-v1",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
	s->healthy=true;
	if(fd<0&&errno==ENOENT)return true;
	if(!private_fd(fd,false)){if(fd>=0)close(fd);goto fail;}
	struct stat st;
	if(fstat(fd,&st)||st.st_size>65536){close(fd);goto fail;}
	FILE*f=fdopen(fd,"r");if(!f){close(fd);goto fail;}
	char line[128],a[33],b[11],c[33],extra;size_t ns=0,nw=0;
	bool ok=fgets(line,sizeof(line),f)&&!strcmp(line,"TIMEW-XX-1\n");
	while(ok&&fgets(line,sizeof(line),f)){
		if(!strchr(line,'\n')){ok=false;break;}
		if(sscanf(line,"S %32s %c",a,&extra)==1&&token(a)&&ns<TW_MAX_SESSIONS&&!used(s,a))
			strcpy(s->sessions[ns++].id,a);
		else if(sscanf(line,"W %32s %10s %32s %c",a,b,c,&extra)==3&&tw_store_session(s,a)&&
			tw_store_name(b)&&token(c)&&nw<TW_MAX_WINDOWS&&!used(s,c)&&!row(s,a,b)){
			struct tw_window_row*w=&s->windows[nw++];strcpy(w->session,a);strcpy(w->name,b);strcpy(w->identity,c);
		}else ok=false;
	}
	if(ferror(f))ok=false;
	fclose(f);if(ok)return true;
fail:
	tw_store_close(s);return false;
}
void tw_store_close(struct tw_identity_store*s) {
	s->healthy=false;if(s->lockfd>=0)close(s->lockfd);if(s->dirfd>=0)close(s->dirfd);
	s->dirfd=s->lockfd=-1;
}
bool tw_store_create(struct tw_identity_store*s,char id[TW_ID_LEN+1]){
	if(!s->healthy)return false;
	for(size_t i=0;i<TW_MAX_SESSIONS;i++)if(!s->sessions[i].id[0]){
		if(!random_id(id)||used(s,id))return false;
		strcpy(s->sessions[i].id,id);return write_state(s);}
	return false;
}
bool tw_store_delete_session(struct tw_identity_store*s,const char*id){
	if(!tw_store_session(s,id))return false;
	for(size_t i=0;i<TW_MAX_WINDOWS;i++)if(!strcmp(s->windows[i].session,id))memset(&s->windows[i],0,sizeof(s->windows[i]));
	for(size_t i=0;i<TW_MAX_SESSIONS;i++)if(!strcmp(s->sessions[i].id,id))memset(&s->sessions[i],0,sizeof(s->sessions[i]));
	return write_state(s);
}
const char *tw_store_lookup(struct tw_identity_store*s,const char*session,const char*name){
	if(!tw_store_session(s,session)||!tw_store_name(name))return NULL;
	struct tw_window_row*w=row(s,session,name);return w?w->identity:NULL;
}
bool tw_store_add(struct tw_identity_store*s,const char*session,const char*name,const char*transfer,char identity[TW_ID_LEN+1]){
	if(!tw_store_session(s,session)||!tw_store_name(name)||row(s,session,name))return false;
	for(size_t i=0;i<TW_MAX_WINDOWS;i++)if(!s->windows[i].identity[0]){
		if(transfer){if(!token(transfer)||used(s,transfer))return false;strcpy(identity,transfer);}
		else if(!random_id(identity)||used(s,identity))return false;
		struct tw_window_row*w=&s->windows[i];strcpy(w->session,session);strcpy(w->name,name);strcpy(w->identity,identity);
		return write_state(s);}
	return false;
}
bool tw_store_delete(struct tw_identity_store*s,const char*session,const char*name){
	if(!tw_store_session(s,session)||!tw_store_name(name))return false;
	struct tw_window_row*w=row(s,session,name);if(!w)return true;memset(w,0,sizeof(*w));return write_state(s);
}
