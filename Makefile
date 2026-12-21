# mask-security: Mask lives in where-is-my-eye/. Things kept for later are in planned/ (not built).
# These pass every command on to where-is-my-eye/, and leave the built mask here too.
# HOW THIS FILE FITS IN: "make" here builds Mask inside where-is-my-eye/ and copies the finished
# "mask" program up to this folder. install, test and clean are simply passed on to that folder's Makefile.
all:
	$(MAKE) -C where-is-my-eye
	cp where-is-my-eye/mask mask
	$(MAKE) -C simple-trick/carapace
# install, test and clean go to both programs: mask itself, then Carapace (Simple Trick)
install test clean:
	$(MAKE) -C where-is-my-eye $@
	$(MAKE) -C simple-trick/carapace $@
.PHONY: all install test clean
