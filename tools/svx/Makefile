# Host test of the SVXConnect app (APP > SVXConnect): `make` builds and runs them, nothing contacts a reflector.
# - svx_proto_test: src/svx_proto.c, what the app reads of its helper: the talkgroups and their priorities, who talks
#   on which, the recent overs, the selection and the lock, the transmission's events, the certificate.
# - svx_link_test: src/voice_link.c, the Simplex repeater Zello and SVXConnect share, with SVXConnect's name: the
#   cases of tools/zello/zello_link_test.c (only inside the amateur bands, both ways, the limits, the operator first,
#   no loop, the CW ID) and the words that carry the name.
# - svx_helper_test.py: svxconnect --stdio (tools/svxconnect/build.sh's native build, SVX_BIN= another) as the app
#   runs it, against SVXConnect's fake reflector on 127.0.0.1, its lines read by src/svx_proto.c (svx_proto_dump).
#   The first build clones SVXConnect-CLI from GitHub; later ones take it from $HOME/.cache/openx6x00/svxconnect.
# - svx_v2_test.py: the same helper on a reflector of protocol 2 (#773), a stand-in that says what SvxLink's own was
#   recorded saying (reflector_v2.py): the login with an auth key byte for byte, both ways of audio, a key that is wrong,
#   missing, damaged or another reflector's, strangers' datagrams, and the key in nothing it says, logs or sends.
# - svx_switch_test.py: the app's profiles (src/svx_profiles.c, through svx_profiles_dump): over to another reflector
#   and back, neither of them gets anything made with the other one's key. One test starts at the web page's Save
#   (webserver apps.py) and needs BOTTLE, a folder with bottle.py: as in tools/secrets, by default the radio's own.
# The three .py take about a minute one after the other, most of it waiting; `make -j4` runs them at once.
SRC    := ../../src
TOP    := ../..
BOTTLE ?= $(patsubst %/,%,$(dir $(firstword $(wildcard \
              $(TOP)/../AetherX6200Buildroot/build/build/python-bottle-*/bottle.py \
              $(TOP)/../AetherX6100Buildroot/build/build/python-bottle-*/bottle.py))))
CFLAGS := -std=gnu11 -Wall -Wextra -Werror -O1 -g -I $(SRC)

all: test

svx_proto_test: svx_proto_test.c $(SRC)/svx_proto.c $(SRC)/svx_proto.h
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o $@ svx_proto_test.c $(SRC)/svx_proto.c

svx_proto_dump: svx_proto_dump.c $(SRC)/svx_proto.c $(SRC)/svx_proto.h
	$(CC) $(CFLAGS) -o $@ svx_proto_dump.c $(SRC)/svx_proto.c

svx_profiles_dump: svx_profiles_dump.c $(SRC)/svx_profiles.c $(SRC)/svx_profiles.h
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o $@ svx_profiles_dump.c $(SRC)/svx_profiles.c

svx_link_test: svx_link_test.c ../zello/zello_link_test.c $(SRC)/voice_link.c $(SRC)/voice_link.h \
               $(SRC)/cfg/ham_bands.c
	$(CC) $(CFLAGS) -o $@ svx_link_test.c $(SRC)/voice_link.c $(SRC)/cfg/ham_bands.c -lm

test: words helper v2 switch

words: svx_proto_test svx_link_test
	./svx_proto_test
	./svx_link_test

helper: svx_proto_dump native
	python3 -I -B svx_helper_test.py

v2: svx_proto_dump native
	python3 -I -B svx_v2_test.py

switch: svx_proto_dump svx_profiles_dump native
	BOTTLE=$(if $(BOTTLE),$(abspath $(BOTTLE))) python3 -I -B svx_switch_test.py

# The helper for this PC, built once before the tests that each ask for it
native:
	$(if $(SVX_BIN),@true,bash ../svxconnect/build.sh > /dev/null)

clean:
	rm -f svx_proto_test svx_proto_dump svx_link_test svx_profiles_dump

.PHONY: all test words helper v2 switch native clean
