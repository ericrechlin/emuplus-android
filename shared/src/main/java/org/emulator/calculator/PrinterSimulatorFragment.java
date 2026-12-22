// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

package org.emulator.calculator;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.os.Bundle;
import android.util.AttributeSet;
import android.util.Log;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.ScrollView;
import android.widget.LinearLayout;
import android.content.res.ColorStateList;
import android.widget.RelativeLayout;
import android.widget.ImageButton;
import android.util.TypedValue;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatDialogFragment;
import androidx.appcompat.widget.PopupMenu;
import androidx.appcompat.widget.Toolbar;

import com.google.android.material.tabs.TabLayout;
import androidx.core.content.FileProvider;
import androidx.viewpager.widget.PagerAdapter;
import androidx.viewpager.widget.ViewPager;

import java.io.File;
import java.io.FileOutputStream;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;


public class PrinterSimulatorFragment extends AppCompatDialogFragment {

    private static final String TAG = "PrinterSimulator";
    private boolean debug = false;
    private PrinterSimulator printerSimulator;
    private TextView textViewPrinterText;
    private ScrollView scrollViewPrinterText;
    private PrinterGraphView printerGraphView;

    /** A first page that an app adds to the printer screen: a picture of the printer at work. */
    public interface PageFactory {
        CharSequence title(Context context);
        View create(Context context, PrinterSimulator printer);
    }

    /** null: the screen has its textual and graphical pages only. */
    public static PageFactory extraPage;

    private static final String PREFS = "printer", TAB = "tab";

    public PrinterSimulatorFragment() {
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

		setStyle(AppCompatDialogFragment.STYLE_NO_FRAME, Utils.resId(this, "style", "AppTheme"));
    }

    @NonNull
    @Override
    public Dialog onCreateDialog(Bundle savedInstanceState) {
        Dialog dialog = super.onCreateDialog(savedInstanceState);
		dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        return dialog;
    }

    @Override
    public View onCreateView(@NonNull LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {
        if (printerSimulator == null) {
            // Android made this screen again by itself (the theme changed to dark, a keyboard was connected,
            // or the app came back after it was stopped): that copy has no printer and crashed below. It
            // closes; Show Printer opens the screen of the new activity's printer.
            if (getShowsDialog()) dismissAllowingStateLoss();
            return new View(inflater.getContext());
        }

        String title = getString(Utils.resId(this, "string", "dialog_printer_simulator_title"));
        if(printerSimulator != null)
            title = printerSimulator.getTitle();
        Dialog dialog = getDialog();
        if(dialog != null)
            dialog.setTitle(title);


        // Inflate the layout for this fragment
        View view = inflater.inflate(Utils.resId(this, "layout", "fragment_printer_simulator"), container, false);

        // Toolbar

        Toolbar toolbar = view.findViewById(Utils.resId(this, "id", "my_toolbar"));
		toolbar.setTitle(title);
		if (getShowsDialog()) {
            Utils.colorizeDrawableWithColor(requireContext(), toolbar.getNavigationIcon(), android.R.attr.colorForeground);
            toolbar.setNavigationOnClickListener(
                    v -> dismiss()
            );
        }
        // the screen that is shown is the one the printer tells about new output
        textViewPrinterText = null;
        printerGraphView = null;
        setPrinterSimulator(printerSimulator);
        toolbar.inflateMenu(Utils.resId(this, "menu", "fragment_printer_simulator"));
        Toolbar.OnMenuItemClickListener onMenuItem = item -> {
            if(item.getItemId() == Utils.resId(PrinterSimulatorFragment.this, "id", "menu_printer_simulator_share_text")) {
                Intent intent = new Intent(Intent.ACTION_SEND);
                intent.setType("text/plain");
                intent.putExtra(Intent.EXTRA_SUBJECT, getString(Utils.resId(PrinterSimulatorFragment.this, "string", "message_printer_share_text")));
                intent.putExtra(Intent.EXTRA_TEXT, printerSimulator.getText());
                startActivity(Intent.createChooser(intent, getString(Utils.resId(PrinterSimulatorFragment.this, "string", "message_printer_share_text"))));
            } else if(item.getItemId() == Utils.resId(PrinterSimulatorFragment.this, "id", "menu_printer_simulator_share_graphic")) {
                String imageFilename = "HPPrinter-" + new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.US).format(new Date());
                try {
                    Bitmap paperBitmap = printerSimulator.getImage();
                    Bitmap croppedPaperBitmap = Bitmap.createBitmap(paperBitmap.getWidth(), printerSimulator.getPaperHeight(), Bitmap.Config.ARGB_8888);
                    Canvas canvas = new Canvas(croppedPaperBitmap);
                    Paint paint = new Paint();
					paint.setAntiAlias(false);
					paint.setFilterBitmap(false);
                    canvas.drawBitmap(paperBitmap, 0, 0, paint);

                    Activity activity = getActivity();
                    if(activity != null) {
                        File storagePath = new File(activity.getExternalCacheDir(), "");
                        File imageFile = File.createTempFile(imageFilename, ".png", storagePath);
                        FileOutputStream fileOutputStream = new FileOutputStream(imageFile);
                        croppedPaperBitmap.compress(Bitmap.CompressFormat.PNG, 90, fileOutputStream);
                        fileOutputStream.close();

                        String subject = getString(Utils.resId(PrinterSimulatorFragment.this, "string", "message_printer_share_graphic"));
						Intent intent = new Intent(android.content.Intent.ACTION_SEND);
						intent.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
						intent.putExtra(Intent.EXTRA_SUBJECT, subject);
						intent.putExtra(Intent.EXTRA_TITLE, subject);
						intent.setFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
						intent.putExtra(Intent.EXTRA_STREAM, FileProvider.getUriForFile(getActivity(), getActivity().getPackageName() + ".provider", imageFile));
						intent.setType("image/png");
//	                    intent.setDataAndType(FileProvider.getUriForFile(getActivity(), getActivity().getPackageName() + ".provider", imageFile), "image/png");
                        startActivity(Intent.createChooser(intent, getString(Utils.resId(PrinterSimulatorFragment.this, "string", "message_printer_share_graphic"))));
                    }
                } catch (Exception e) {
                    e.printStackTrace();
                    Utils.showAlert(getActivity(), e.getMessage());
                }
            } else if(item.getItemId() == Utils.resId(PrinterSimulatorFragment.this, "id", "menu_printer_simulator_change_paper")) {
                printerSimulator.changePaper();
                printerGraphView.updatePaperLayout();
                textViewPrinterText.setText("");
                if(printerGraphView != null) {
                    printerGraphView.updatePaperLayout();
                    printerGraphView.invalidate();
                }
            }
            return true;
        };
        toolbar.setOnMenuItemClickListener(onMenuItem);
        setMenuVisibility(true);

        // ViewPager with Text and Graph

        ViewPager pager = view.findViewById(Utils.resId(this, "id", "viewPagerPrinter"));
        final int extra = extraPage == null ? 0 : 1;
        pager.setOffscreenPageLimit(1 + extra);     // every page stays: they follow the printer
        pager.setAdapter(new PagerAdapter() {

            @NonNull
            public Object instantiateItem(@NonNull ViewGroup container, int position) {
                if (position < extra) {
                    View page = extraPage.create(container.getContext(), printerSimulator);
                    container.addView(page);
                    return page;
                }
                if (position == extra) {
                    ViewGroup layoutPagePrinterText = container.findViewById(Utils.resId(PrinterSimulatorFragment.this, "id", "page_printer_text"));
                    textViewPrinterText = container.findViewById(Utils.resId(PrinterSimulatorFragment.this, "id", "printer_text"));
                    scrollViewPrinterText = container.findViewById(Utils.resId(PrinterSimulatorFragment.this, "id", "printer_text_scroll"));
                    updatePaper(printerSimulator.getText());
                    return layoutPagePrinterText;
                } else {
                    ViewGroup layoutPagePrinterGraphic = container.findViewById(Utils.resId(PrinterSimulatorFragment.this, "id", "page_printer_graphic"));
                    ViewGroup pagePrinterGraphicContainer = container.findViewById(Utils.resId(PrinterSimulatorFragment.this, "id", "printer_graphic_container"));
                    printerGraphView = new PrinterGraphView(getActivity());
                    printerGraphView.setBitmap(printerSimulator.getImage());
                    pagePrinterGraphicContainer.addView(printerGraphView);
                    return layoutPagePrinterGraphic;
                }
            }

            @Override
            public CharSequence getPageTitle(int position) {
                // Generate title based on item position
                if (position < extra) return extraPage.title(requireContext());
                switch (position - extra) {
                    case 0:
                        return getString(Utils.resId(PrinterSimulatorFragment.this, "string", "tab_printer_textual"));
                    case 1:
                        return getString(Utils.resId(PrinterSimulatorFragment.this, "string", "tab_printer_graphical"));
                    default:
                        return null;
                }
            }

            @Override
            public int getCount() {
                return 2 + extra;
            }

            @Override
            public boolean isViewFromObject(@NonNull View view, @NonNull Object object) {
                return view == object;
            }
        });
        SharedPreferences prefs = requireContext().getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        pager.setCurrentItem(Math.min(prefs.getInt(TAB, 0), 1 + extra), false);
        pager.addOnPageChangeListener(new ViewPager.SimpleOnPageChangeListener() {
            @Override
            public void onPageSelected(int position) {
                prefs.edit().putInt(TAB, position).apply();
            }
        });
        if (!getShowsDialog()) fitInPanel(view, toolbar, pager, onMenuItem);

        return view;
    }

    /**
     * Part of a screen, beside the calculator: there is nothing to close and little room, so no toolbar. A row of
     * icons shares the width and the menu button ends it. (A row of TabLayout tabs has a minimum width for each tab,
     * and three of them do not fit a phone's panel.)
     */
    private void fitInPanel(View view, Toolbar toolbar, ViewPager pager, Toolbar.OnMenuItemClickListener onMenuItem) {
        Context context = requireContext();
        float dp = getResources().getDisplayMetrics().density;
        int rowHeight = Math.round(48 * dp), menuWidth = Math.round(40 * dp);
        toolbar.setVisibility(View.GONE);
        TabLayout tabs = view.findViewById(Utils.resId(this, "id", "tabLayout"));
        ColorStateList colors = tabs.getTabTextColors();
        tabs.setVisibility(View.GONE);
        ((RelativeLayout.LayoutParams) pager.getLayoutParams()).topMargin = rowHeight;

        LinearLayout row = new LinearLayout(context);
        row.setTag("printer-tabs");
        String[] icons = {"ic_print_black_24dp", "ic_description_black_24dp", "ic_wallpaper_black_24dp"};
        int count = pager.getAdapter().getCount();
        View[] marks = new View[count];
        ImageButton[] buttons = new ImageButton[count];
        for (int i = 0; i < count; i++) {
            final int page = i;
            LinearLayout cell = new LinearLayout(context);
            cell.setOrientation(LinearLayout.VERTICAL);
            ImageButton button = new ImageButton(context);
            button.setImageResource(Utils.resId(this, "drawable", icons[i + icons.length - count]));
            button.setImageTintList(colors);
            button.setContentDescription(pager.getAdapter().getPageTitle(i));
            TypedValue ripple = new TypedValue();
            context.getTheme().resolveAttribute(android.R.attr.selectableItemBackground, ripple, true);
            button.setBackgroundResource(ripple.resourceId);
            button.setOnClickListener(v -> pager.setCurrentItem(page));
            View mark = new View(context);
            mark.setBackgroundColor(colors.getColorForState(new int[]{android.R.attr.state_selected}, colors.getDefaultColor()));
            cell.addView(button, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
            cell.addView(mark, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, Math.round(2 * dp)));
            row.addView(cell, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f));
            marks[i] = mark;
            buttons[i] = button;
        }
        Runnable select = () -> {
            for (int i = 0; i < count; i++) {
                boolean on = i == pager.getCurrentItem();
                buttons[i].setSelected(on);
                marks[i].setVisibility(on ? View.VISIBLE : View.INVISIBLE);
            }
        };
        select.run();
        pager.addOnPageChangeListener(new ViewPager.SimpleOnPageChangeListener() {
            @Override
            public void onPageSelected(int position) {
                select.run();
            }
        });
        RelativeLayout.LayoutParams rowPlace = new RelativeLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, rowHeight);
        rowPlace.setMarginEnd(menuWidth);
        ((ViewGroup) view).addView(row, rowPlace);

        ImageButton more = new ImageButton(context);
        more.setImageResource(Utils.resId(this, "drawable", "ic_more_vert_black_24dp"));
        more.setImageTintList(colors);
        more.setTag("printer-menu");
        TypedValue background = new TypedValue();
        context.getTheme().resolveAttribute(android.R.attr.selectableItemBackgroundBorderless, background, true);
        more.setBackgroundResource(background.resourceId);
        more.setContentDescription(getString(androidx.appcompat.R.string.abc_action_menu_overflow_description));
        more.setOnClickListener(button -> {
            PopupMenu popup = new PopupMenu(context, button);
            popup.inflate(Utils.resId(this, "menu", "fragment_printer_simulator"));
            popup.setOnMenuItemClickListener(onMenuItem::onMenuItemClick);
            popup.show();
        });
        RelativeLayout.LayoutParams place = new RelativeLayout.LayoutParams(menuWidth, rowHeight);
        place.addRule(RelativeLayout.ALIGN_PARENT_END);
        ((ViewGroup) view).addView(more, place);
    }

    private void updatePaper(String textAppended) {
        if(debug) Log.d(TAG, "updatePaper(" + textAppended + ")");
        if(textViewPrinterText != null) {
            textViewPrinterText.append(textAppended);
            scrollViewPrinterText.fullScroll(View.FOCUS_DOWN);
        }
        if(printerGraphView != null) {
            printerGraphView.updatePaperLayout();
            printerGraphView.invalidate();
        }
    }

    public void setPrinterSimulator(PrinterSimulator printerSimulator) {
        this.printerSimulator = printerSimulator;
        this.printerSimulator.setOnPrinterUpdateListener(textAppended -> {
            Activity activity = getActivity();
            if(activity != null)
                activity.runOnUiThread(() -> {
                    if(debug) Log.d(TAG, "onPrinterUpdate(" + textAppended + ")");
                    updatePaper(textAppended);
                });
        });
    }


    class PrinterGraphView extends PanAndScaleView {

        Paint paintBitmap = new Paint();
        Bitmap bitmap;

        public PrinterGraphView(Context context) {
            super(context);
            commonInitialization();
        }

        public PrinterGraphView(Context context, AttributeSet attrs) {
            super(context, attrs);
            commonInitialization();
        }

        private void commonInitialization() {
            setShowScaleThumbnail(true);
            scaleThumbnailColor = Color.GRAY;

			paintBitmap.setAntiAlias(false);
			paintBitmap.setFilterBitmap(false);
        }

        public void setBitmap(Bitmap bitmap) {
            this.bitmap = bitmap;
        }

        public void updateLayoutView() {
            if(bitmap != null && virtualSizeHeight > 1 && bitmap.getWidth() > 0.0f && getWidth() > 0.0f) {
                float translateX, translateY, scale;
                scale = viewSizeWidth / virtualSizeWidth;
                translateX = 0;
                translateY = viewSizeHeight - scale * virtualSizeHeight;

                viewScaleFactorX = scale;
                viewScaleFactorY = scale;
                scaleFactorMin = scale;
                scaleFactorMax = maxZoom * scaleFactorMin;
                viewPanOffsetX = translateX;
                viewPanOffsetY = translateY;
            }
        }

        protected void constrainPan(boolean center) {

            // Keep the panning limits and the image centered.
            float viewWidth = viewSizeWidth;
            float viewHeight = viewSizeHeight;
            if(viewWidth == 0.0f){
                viewWidth = 1.0f;
                viewHeight = 1.0f;
            }
            float virtualWidth = virtualSizeWidth;
            float virtualHeight = virtualSizeHeight;
            if(virtualWidth == 0.0f){
                virtualWidth = 1.0f;
                virtualHeight = 1.0f;
            }
            float viewRatio = viewHeight / viewWidth;
            float imageRatio = virtualHeight / virtualWidth;
            float viewPanMinX = viewSizeWidth - virtualWidth * viewScaleFactorX;
            float viewPanMinY = viewSizeHeight - virtualHeight * viewScaleFactorY;
            if(viewRatio > imageRatio) {
                // Keep the panning X limits.
                if(viewPanOffsetX < viewPanMinX)
                    viewPanOffsetX = viewPanMinX;
                else if(viewPanOffsetX > 0f)
                    viewPanOffsetX = 0f;

                if(/*center &&*/ viewPanMinY > 0f)
                    // Keep the image at the bottom of the view.
                    viewPanOffsetY = viewPanMinY; // / 2.0f;
                else {
                    if(viewPanOffsetY > 0f)
                        viewPanOffsetY = 0f;
                    else if(viewPanOffsetY < viewPanMinY)
                        viewPanOffsetY = viewPanMinY;
                }
            } else {
                // Keep the panning Y limits.
                if(viewPanOffsetY < viewPanMinY)
                    viewPanOffsetY = viewPanMinY;
                else if(viewPanOffsetY > 0f)
                    viewPanOffsetY = 0f;

                // Keep the image centered horizontally.
                if(center && viewPanMinX > 0f)
                    viewPanOffsetX = viewPanMinX / 2.0f;
                else {
                    if(viewPanOffsetX > 0f)
                        viewPanOffsetX = 0f;
                    else if(viewPanOffsetX < viewPanMinX)
                        viewPanOffsetX = viewPanMinX;
                }
            }
        }

        public void updatePaperLayout() {
            int paperHeight = printerSimulator.getPaperHeight();
            setEnablePanAndScale(paperHeight > 1);
            setVirtualSize(bitmap.getWidth(), paperHeight);
            updateLayoutView();
        }

        @Override
        protected void onSizeChanged(int viewWidth, int viewHeight, int oldViewWidth, int oldViewHeight) {
            viewSizeWidth = viewWidth;
            viewSizeHeight = viewHeight;
            updatePaperLayout();
        }

        @Override
        protected void onCustomDraw(Canvas canvas) {
            canvas.drawColor(Color.BLACK);
            Rect paperclip = new Rect(0, 0, bitmap.getWidth(), printerSimulator.getPaperHeight());
            canvas.drawBitmap(this.bitmap, paperclip, paperclip, paintBitmap);
        }
    }
}
