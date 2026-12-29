# for main.cpp and dim.c, beside the SDK's spec/coredll.spec
@dll COREDLL.dll
BOOL MoveFileW(LPCWSTR from, LPCWSTR to);
void GetLocalTime(void *systemtime);
