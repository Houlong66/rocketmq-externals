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

package org.rocksdb;

/**
 * Helper class that provides a single JNI call to seek + read N entries
 * from a RocksDB iterator into a flat byte array. This eliminates per-entry
 * JNI boundary overhead and JNI object creation for sequential reads
 * (e.g., consume queue batch reads, lag estimation scans).
 *
 * <p>Only 1 JNI object (the result byte[]) is created per call.
 * Benchmark: ~75μs for 800 × 28B entries, vs ~197μs Java Iterator, ~923μs multiGet(32)×25.
 */
public class SeekAndReadNHelper {

    /**
     * Seek to {@code startKey} and read up to {@code count} fixed-size values into a
     * single flat byte array in one JNI call.
     *
     * <p>The returned array has length {@code actualCount * valueSize}.
     * The i-th value occupies bytes {@code [i * valueSize, (i+1) * valueSize)}.
     * Actual count of entries read = {@code result.length / valueSize}.
     *
     * @param db          the RocksDB instance
     * @param cfh         column family handle
     * @param readOptions read options (will be copied internally; caller's instance is not modified)
     * @param startKey    the key to seek to (inclusive)
     * @param upperBound  iteration upper bound (exclusive); used as iterate_upper_bound
     * @param count       maximum number of values to read
     * @param valueSize   fixed size of each value in bytes (e.g., 28 for CQ entries)
     * @return flat byte[] of concatenated values; length = actualCount * valueSize
     * @throws RocksDBException on iterator error
     */
    public static byte[] seekAndReadNFlat(
            RocksDB db, ColumnFamilyHandle cfh, ReadOptions readOptions,
            byte[] startKey, byte[] upperBound, int count, int valueSize) throws RocksDBException {
        return seekAndReadNFlat0(
            db.nativeHandle_, cfh.nativeHandle_, readOptions.nativeHandle_,
            startKey, startKey.length,
            upperBound, upperBound.length,
            count, valueSize);
    }

    private static native byte[] seekAndReadNFlat0(
        long dbHandle, long cfHandle, long readOptHandle,
        byte[] startKey, int startKeyLen,
        byte[] upperBound, int upperBoundLen,
        int count, int valueSize) throws RocksDBException;
}
