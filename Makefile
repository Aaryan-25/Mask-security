# mask-security: Mask lives in where-is-my-eye/. Things kept for later are in planned/ (not built).
# These pass every command on to where-is-my-eye/, and leave the built mask here too.
all:
	$(MAKE) -C where-is-my-eye
	cp where-is-my-eye/mask mask
install test clean:
	$(MAKE) -C where-is-my-eye $@
.PHONY: all install test clean
