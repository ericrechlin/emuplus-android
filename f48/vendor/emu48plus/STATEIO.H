// A short write is a failed state save, even when WriteFile returns TRUE.
static __inline BOOL WriteStateBytes(HANDLE hFile, const void *data, DWORD size)
{
	DWORD written;

	return WriteFile(hFile,data,size,&written,NULL) && written == size;
}
