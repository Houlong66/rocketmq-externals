/*
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.
 * The ASF licenses this file to You under the Apache License, Version 2.0
 * (the "License"); you may not use this file except in compliance with
 * the License.  You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <jni.h>

#include <algorithm>
#include <cstring>

#include "include/org_rocksdb_SeekAndReadNHelper.h"
#include "rocksjni/portal.h"
#include "rocksdb/db.h"
#include "rocksdb/iterator.h"
#include "rocksdb/options.h"
#include "rocksdb/slice.h"

/*
 * Class:     org_rocksdb_SeekAndReadNHelper
 * Method:    seekAndReadNFlat0
 * Signature: (JJJ[BI[BIII)[B
 *
 * Seek + N x next in a single JNI call. Values are memcpy'd into a single
 * contiguous C++ buffer, then returned as one byte[actualCount * valueSize].
 * Only 1 JNI object is created.
 */
jbyteArray Java_org_rocksdb_SeekAndReadNHelper_seekAndReadNFlat0(
    JNIEnv* env, jclass /*jcls*/,
    jlong db_handle, jlong cf_handle, jlong read_opt_handle,
    jbyteArray jstart_key, jint jstart_key_len,
    jbyteArray jupper_bound, jint jupper_bound_len,
    jint jcount, jint jvalue_size) {

  // --- 1. Restore native pointers ---
  auto* db = reinterpret_cast<ROCKSDB_NAMESPACE::DB*>(db_handle);
  auto* cf = reinterpret_cast<ROCKSDB_NAMESPACE::ColumnFamilyHandle*>(cf_handle);
  auto* read_options =
      reinterpret_cast<ROCKSDB_NAMESPACE::ReadOptions*>(read_opt_handle);

  // --- 2. Extract startKey ---
  std::unique_ptr<char[]> start_key_buf(new char[jstart_key_len]);
  if (start_key_buf == nullptr) {
    ROCKSDB_NAMESPACE::RocksDBExceptionJni::ThrowNew(
        env, "Failed to allocate start key buffer");
    return nullptr;
  }
  env->GetByteArrayRegion(jstart_key, 0, jstart_key_len,
                          reinterpret_cast<jbyte*>(start_key_buf.get()));
  if (env->ExceptionCheck()) {
    return nullptr;
  }
  ROCKSDB_NAMESPACE::Slice start_key_slice(start_key_buf.get(), jstart_key_len);

  // --- 3. Extract upperBound ---
  std::unique_ptr<char[]> upper_bound_buf(new char[jupper_bound_len]);
  if (upper_bound_buf == nullptr) {
    ROCKSDB_NAMESPACE::RocksDBExceptionJni::ThrowNew(
        env, "Failed to allocate upper bound buffer");
    return nullptr;
  }
  env->GetByteArrayRegion(jupper_bound, 0, jupper_bound_len,
                          reinterpret_cast<jbyte*>(upper_bound_buf.get()));
  if (env->ExceptionCheck()) {
    return nullptr;
  }
  ROCKSDB_NAMESPACE::Slice upper_bound_slice(upper_bound_buf.get(),
                                             jupper_bound_len);

  // --- 4. Copy ReadOptions and set iterate_upper_bound ---
  // Must copy to avoid mutating caller's ReadOptions (thread safety).
  ROCKSDB_NAMESPACE::ReadOptions opts(*read_options);
  opts.iterate_upper_bound = &upper_bound_slice;

  // --- 5. Create iterator, seek, and memcpy values into flat buffer ---
  std::unique_ptr<ROCKSDB_NAMESPACE::Iterator> it(
      db->NewIterator(opts, cf));

  it->Seek(start_key_slice);

  const size_t value_size = static_cast<size_t>(jvalue_size);
  std::unique_ptr<char[]> buf(new char[static_cast<size_t>(jcount) * value_size]);
  if (buf == nullptr) {
    ROCKSDB_NAMESPACE::RocksDBExceptionJni::ThrowNew(
        env, "Failed to allocate flat result buffer");
    return nullptr;
  }

  int actual_count = 0;
  for (; actual_count < jcount && it->Valid(); actual_count++) {
    auto val = it->value();
    size_t copy_len = std::min(val.size(), value_size);
    std::memcpy(buf.get() + static_cast<size_t>(actual_count) * value_size,
                val.data(), copy_len);
    // Zero-pad if value is shorter than valueSize
    if (copy_len < value_size) {
      std::memset(buf.get() + static_cast<size_t>(actual_count) * value_size + copy_len,
                  0, value_size - copy_len);
    }
    it->Next();
  }

  // --- 6. Check iterator status ---
  ROCKSDB_NAMESPACE::Status s = it->status();
  if (!s.ok()) {
    ROCKSDB_NAMESPACE::RocksDBExceptionJni::ThrowNew(env, s);
    return nullptr;
  }

  // --- 7. Create single Java byte[] of exact size ---
  jsize result_len = static_cast<jsize>(actual_count) * jvalue_size;
  jbyteArray jresult = env->NewByteArray(result_len);
  if (jresult == nullptr) {
    // OutOfMemoryError already pending
    return nullptr;
  }

  env->SetByteArrayRegion(jresult, 0, result_len,
                          reinterpret_cast<jbyte*>(buf.get()));
  if (env->ExceptionCheck()) {
    env->DeleteLocalRef(jresult);
    return nullptr;
  }

  return jresult;
}
