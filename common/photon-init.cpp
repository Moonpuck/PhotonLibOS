/*
Copyright 2022 The Photon Authors

Licensed under the Apache License, Version 2.0 (the "License");
you may not use this file except in compliance with the License.
You may obtain a copy of the License at

    http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software
distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
See the License for the specific language governing permissions and
limitations under the License.
*/

#include <photon/photon.h>

namespace photon {

// The default init() wrapper lives in this translation unit so that
// test/ci-tools.cpp can supply its own photon::init() override without a
// duplicate-symbol collision: a static link that already has the override
// satisfies the symbol from ci-tools.o and never pulls this object file, while
// the implementation (__photon_init) stays in photon.cpp.
int __photon_init(uint64_t event_engine, uint64_t io_engine, const PhotonOptions& options);

int init(uint64_t event_engine, uint64_t io_engine, const PhotonOptions& options) {
    return __photon_init(event_engine, io_engine, options);
}

} // namespace photon
