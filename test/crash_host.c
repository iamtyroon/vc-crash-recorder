#include <windows.h>
#include <stdio.h>
int main(void){
  LoadLibraryA("CrashRecorder.asi");
  Sleep(1500);
  HANDLE f=CreateFileA("CrashLogs\\force_report.txt",GENERIC_WRITE,0,NULL,CREATE_ALWAYS,0,NULL); CloseHandle(f);
  Sleep(2500);
  puts("now real crash"); fflush(stdout);
  *(volatile int*)0x26 = 1;
  return 0;
}
