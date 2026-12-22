#include <jni.h>
#include <stdio.h>
#define P Java_com_amazon_ebook_framework_impl_LCDDevice_
static void arr(JNIEnv*e,const char*n,void*o,long b,long c,long d){ 
 /* print raw args; if the 3rd argument looks like an object, try it as an int[] */
 if((unsigned long)o>100000){ jclass ia=(*e)->FindClass(e,"[I"); jclass ba=(*e)->FindClass(e,"[B"); if((*e)->IsInstanceOf(e,o,ia)||(*e)->IsInstanceOf(e,o,ba)){ int isb=(*e)->IsInstanceOf(e,o,ba); int l=(*e)->GetArrayLength(e,o); fprintf(stderr,"LCD %s len=%d (%ld %ld %ld):",n,l,b,c,d); 
   if(isb){jbyte*x=(*e)->GetByteArrayElements(e,o,0); for(int i=0;i<l;i++) if(x[i]) fprintf(stderr," %d=%d",i,x[i]); }
   else {jint*x=(*e)->GetIntArrayElements(e,o,0); for(int i=0;i<l;i++) if(x[i]) fprintf(stderr," %d=%d",i,x[i]);} fprintf(stderr,"\n"); return; } }
 fprintf(stderr,"LCD %s %ld %ld %ld %ld\n",n,(long)o,b,c,d); }
jlong Java_com_amazon_ebook_framework_impl_LCDDevice_animate(JNIEnv*e,jobject t,void*a,long b,long c,long d){return 0;}
jlong Java_com_amazon_ebook_framework_impl_LCDDevice_close(void){return 0;}
jlong Java_com_amazon_ebook_framework_impl_LCDDevice_getSegments(JNIEnv*e,jobject t,void*a,long b,long c,long d){ arr(e,"get",a,b,c,d); return 0;}
jlong Java_com_amazon_ebook_framework_impl_LCDDevice_open(void){return 0;}
jlong Java_com_amazon_ebook_framework_impl_LCDDevice_progressBar(void){return 0;}
jlong Java_com_amazon_ebook_framework_impl_LCDDevice_setAll(void){return 0;}
jlong Java_com_amazon_ebook_framework_impl_LCDDevice_setSegments(JNIEnv*e,jobject t,void*a,long b,long c,long d){ arr(e,"set",a,b,c,d); return 0;}
