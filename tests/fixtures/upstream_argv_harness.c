/* SPDX-License-Identifier: EUPL-1.2 */
char **argv_split(int flags,const char *text,int *argc);
void argv_free(char **argv);
int arena[128];int marks[128];int capacity=128;int bad_free;int frees;
void *kmalloc_array(int count,int words,int flags){
 if(flags!=0 || count<=0 || words<=0 || count>capacity/words)return 0;
 int total=count*words;int start=0;
 while(start<=capacity-total){
  int n=0;while(n<total && marks[start+n]==0)n++;
  if(n==total){int j=0;while(j<total){marks[start+j]=-1;j++;}
   marks[start]=total;return &arena[start];}
  start+=n+1;
 }
 return 0;
}
void kfree(void *memory){
 if(memory==0)return;
 int *p=memory;int offset=p-arena;
 if(offset<0 || offset>=128 || marks[offset]<=0){bad_free=1;return;}
 int count=marks[offset];int i=0;while(i<count){marks[offset+i]=0;i++;}
 frees++;
}
char *kstrndup(const char *source,int limit,int flags){
 int n=0;while(n<limit && source[n]!=0)n++;
 char *copy=kmalloc_array(n+1,1,flags);if(copy==0)return 0;
 int i=0;while(i<n){copy[i]=source[i];i++;}copy[n]=0;return copy;
}
int isspace(int c){return c==' ' || c=='\t' || c=='\n' || c=='\r' || c=='\f' || c=='\v';}
int clean(void){int i=0;while(i<128){if(marks[i]!=0)return 0;i++;}return bad_free==0;}
int main(void){
 int count=-1;char **words=argv_split(0," one\t two\nthree ",&count);
 if(words==0 || count!=3 || words[3]!=0)return -1;
 if(words[0][0]!='o' || words[0][3]!=0 || words[1][0]!='t' || words[1][3]!=0)return -2;
 if(words[2][0]!='t' || words[2][4]!='e' || words[2][5]!=0)return -3;
 argv_free(words);if(!clean() || frees!=2)return -4;
 words=argv_split(0," \t\n",&count);
 if(words==0 || count!=0 || words[0]!=0)return -5;
 argv_free(words);if(!clean())return -6;
 words=argv_split(0,"last",0);
 if(words==0 || words[0][0]!='l' || words[1]!=0)return -7;
 argv_free(words);if(!clean())return -8;
 capacity=0;count=123;
 if(argv_split(0,"one two",&count)!=0 || count!=123 || !clean())return -9;
 capacity=8;int before=frees;
 if(argv_split(0,"one two",&count)!=0 || count!=123)return -10;
 if(!clean() || frees!=before+1)return -11;
 return 42;
}
