// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import java.io.File;
import java.io.FileNotFoundException;

/**
 * A provider for the device tests: the calculators save and open their state files through content
 * addresses, as the system file picker hands them out. content://org.emuplus.app.test.files/NAME is
 * the file NAME in the folder "provider" of the app's files.
 */
public class LocalFileProvider extends ContentProvider {
    static final String AUTHORITY = "org.emuplus.app.test.files";

    static File file(android.content.Context context, String name) {
        File dir = new File(context.getFilesDir(), "provider");
        dir.mkdirs();
        return new File(dir, name);
    }

    @Override public boolean onCreate() { return true; }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        String name = uri.getLastPathSegment();
        if (name == null || name.contains("/")) throw new FileNotFoundException(String.valueOf(uri));
        return ParcelFileDescriptor.open(file(getContext(), name), ParcelFileDescriptor.parseMode(mode));
    }

    @Override public Cursor query(Uri uri, String[] p, String s, String[] a, String o) { return null; }
    @Override public String getType(Uri uri) { return "application/octet-stream"; }
    @Override public Uri insert(Uri uri, ContentValues values) { return null; }
    @Override public int delete(Uri uri, String s, String[] a) { return 0; }
    @Override public int update(Uri uri, ContentValues v, String s, String[] a) { return 0; }
}
