.PHONY: edos
edos: git.o $(BUILTIN_OBJS) $(GITLIBS)
	efi64dos-rust-link -o git.exe $(filter %.o,$^) libgit.a edos/*.obj
