/* A profile from a path: the app reads them with cfw_file_read. */
#include <stdio.h>
static int n57_profile_load(const char *path,N57Profile *p,char *error,size_t cap)
{
 static char text[32768];size_t n;FILE *f=fopen(path,"rb");
 if(!f){if(cap)snprintf(error,cap,"not found");return -1;}
 n=fread(text,1,sizeof text-1,f);text[n]=0;fclose(f);
 return n57_profile_parse(text,p,error,cap);
}
