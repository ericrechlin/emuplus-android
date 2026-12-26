package org.emulator.seventy.one;

import android.app.Activity;
import android.app.Dialog;
import android.content.DialogInterface;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;
import android.view.ContextMenu;
import android.view.LayoutInflater;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.EditText;
import android.widget.ListView;
import android.widget.Spinner;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatDialogFragment;
import androidx.appcompat.widget.Toolbar;

import org.emulator.calculator.BundledModuleRoms;
import org.emulator.calculator.BundledModules;
import org.emulator.calculator.NativeLib;
import org.emulator.calculator.Utils;

import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;
import java.util.Objects;


public class PortSettingsFragment extends AppCompatDialogFragment {
    private static final String TAG = "PortSettings";
    private boolean debug = true;

    public static final int INTENT_OPEN_ROM = 71;
    public static final int INTENT_DATA_LOAD = 72;
    public static final int INTENT_DATA_SAVE = 73;

    private Spinner spinnerSelPort;
    private ArrayList<String> listItems = new ArrayList<>();
    private ArrayAdapter<String> adapterListViewPortData;
    private ListView listViewPortData;
    private Button buttonAdd;
    private Button buttonAbort;
    private Button buttonDelete;
    private Button buttonApply;
    private Spinner spinnerType;
    private Spinner spinnerSize;
    private Spinner spinnerChips;
    private EditText editTextFile;
    private Button buttonBrowse;
    private Spinner spinnerHardAddr;
    private Button buttonTCPIP;


    private int nActPort = 0;					// the actual port
    // True only while a module is being added or edited (OnAddPort until
    // ShowPortConfig). This one fragment instance is reused for every
    // opening, and Android restores the previous opening's spinner
    // selections into the new views; such restore callbacks must not edit
    // the configuration.
    private boolean moduleInEdit = false;
    private int nUnits = 0;						// no. of applied port units in the actual port slot
    private String configFilename = "";



    //enum PORT_DATA_TYPE
    private static final int PORT_DATA_INDEX = 0;
    private static final int PORT_DATA_APPLY = 1;
    private static final int PORT_DATA_TYPE = 2;
    private static final int PORT_DATA_BASE = 3;
    private static final int PORT_DATA_SIZE = 4;
    private static final int PORT_DATA_CHIPS = 5;
    private static final int PORT_DATA_DATA = 6;
    private static final int PORT_DATA_FILENAME = 7;
    private static final int PORT_DATA_ADDR_OUT = 8;
    private static final int PORT_DATA_PORT_OUT = 9;
    private static final int PORT_DATA_PORT_IN = 10;
    private static final int PORT_DATA_TCP_ADDR_OUT = 11;
    private static final int PORT_DATA_TCP_PORT_OUT = 12;
    private static final int PORT_DATA_TCP_PORT_IN = 13;
    private static final int PORT_DATA_NEXT_INDEX = 14;
    private static final int PORT_DATA_EXIST = 15;
    private static final int PORT_DATA_IRAMSIG = 16;
    private int nOldState;
    private boolean editorOpen;

    public static native int editPortConfigStart();
    public static native void editPortConfigEnd(int nOldState);
    public static native int calculatorOffState();
    private static native void calculatorKey(int column, boolean down);
    public static native int getPortCfgModuleIndex(int port);
    public static native void loadCurrPortConfig();
    public static native void saveCurrPortConfig();
    public static native void cleanup();
    public static native int getPortCfgInteger(int port, int portIndex, int portDataType);
    public static native String getPortCfgString(int port, int portIndex, int portDataType);
    //public static native char[] getPortCfgData(int port, int portIndex, int portDataType);
    public static native boolean setPortCfgInteger(int port, int portIndex, int portDataType, int value);
    public static native boolean setPortCfgString(int port, int portIndex, int portDataType, String value);
    public static native boolean setPortCfgBytes(int port, int portIndex, int portDataType, char[] value);
    public static native void setPortChanged(int port, int changed);
    public static native void addNewPort(int port, int nItem);
    public static native void configModuleAbort(int nActPort);
    public static native void configModuleDelete(int nActPort, int nItemSelectedModule);
    public static native void deleteNotAppliedModule(int nActPort);
    public static native boolean applyPort(int nPort, int portDataType, String portDataFilename, int portDataSize, int portDataHardAddr, int portDataChips);
    public static native boolean dataLoad(int port, int portIndex, String filename);
    public static native boolean dataSave(int port, int portIndex, String filename);
    public static native void modifyOriginalTCPData(int port, int portIndex);


    public PortSettingsFragment() {
        if (debug) Log.d(TAG, "PortSettingsFragment()");
    }

    @Override
    public void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        ramExport.restore(requireContext(), savedInstanceState);

        if (debug) Log.d(TAG, "onCreate()");

        setStyle(AppCompatDialogFragment.STYLE_NO_FRAME, android.R.style.Theme_Material);
    }

    @NonNull
    @Override
    public Dialog onCreateDialog(Bundle savedInstanceState) {
        if (debug) Log.d(TAG, "onCreateDialog()");

        Dialog dialog = super.onCreateDialog(savedInstanceState);
        Window window = dialog.getWindow();
        if(window != null)
            window.requestFeature(Window.FEATURE_NO_TITLE);
        return dialog;
    }

    @Override
    public View onCreateView(@NonNull LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {

        if (debug) Log.d(TAG, "onCreateView()");

        String title = getString(R.string.dialog_port_configuration_title);
        Dialog dialog = getDialog();
        if(dialog != null)
            dialog.setTitle(title);

        // Inflate the layout for this fragment
        View view = inflater.inflate(R.layout.fragment_port_settings, container, false);

        editorOpen = true;
        saving = false;
        setCancelable(true);
        moduleInEdit = false;          // a new opening never starts mid-edit
        nOldState = editPortConfigStart();


        Toolbar toolbar = view.findViewById(R.id.my_toolbar);
        toolbar.setTitle(title);
        toolbar.setNavigationIcon(R.drawable.ic_keyboard_backspace_white_24dp);
        toolbar.setNavigationOnClickListener(v -> {
            if (!saving) dismiss();
        });
        toolbar.inflateMenu(R.menu.fragment_port_settings);
        toolbar.setOnMenuItemClickListener(item -> {
            if (saving) return true;
            if(item.getItemId() == R.id.menu_port_settings_modules) {
                OnIncludedModules();
                return true;
            }
            if(item.getItemId() == R.id.menu_port_settings_save) {
                if (debug) Log.d(TAG, "toolbar OnMenuItemClickListener() menu_port_settings_save");
                OnSave();
            }
            return true;
        });
        setMenuVisibility(true);



        // load current port data structure
        loadCurrPortConfig();

        // init port combo box
        spinnerSelPort = view.findViewById(R.id.spinnerSelPort);
        spinnerSelPort.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (saving || position == (int)spinnerSelPort.getTag())
                    return;

                if (debug) Log.d(TAG, "spinnerSelPort OnItemSelectedListener()");

                deleteNotAppliedModule(nActPort);
                nActPort = position;
                ShowPortConfig(nActPort);
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {

            }
        });
        spinnerSelPort.setTag(-1);
        spinnerSelPort.setSelection(1);

        adapterListViewPortData = new ArrayAdapter<>(Objects.requireNonNull(getContext()), R.layout.simple_list_item_1, listItems);
        listViewPortData = view.findViewById(R.id.listViewPortData);
        listViewPortData.setAdapter(adapterListViewPortData);
        registerForContextMenu(listViewPortData);

        buttonAdd = view.findViewById(R.id.buttonAdd);
        buttonAdd.setOnClickListener(v -> {
            if (debug) Log.d(TAG, "buttonAdd OnClickListener()");
            int nItem = listViewPortData.getSelectedItemPosition();
            addNewPort(nActPort, nItem);
            OnAddPort(nActPort);
        });

        buttonAbort = view.findViewById(R.id.buttonAbort);
        buttonAbort.setOnClickListener(v -> {
            if (debug) Log.d(TAG, "buttonAbort OnClickListener()");
            int portModuleIndex = getPortCfgModuleIndex(nActPort);
            if(portModuleIndex != -1) {
                int bApply = getPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_APPLY);
                if(bApply == 0 /*FALSE*/)
                    configModuleAbort(nActPort);
            }

            ShowPortConfig(nActPort);
        });

        buttonDelete = view.findViewById(R.id.buttonDelete);
        buttonDelete.setOnClickListener(v -> {
            if (debug) Log.d(TAG, "buttonDelete OnClickListener()");
            int nItem = listViewPortData.getSelectedItemPosition();
            configModuleDelete(nActPort, nItem);
            ShowPortConfig(nActPort);
        });

        buttonApply = view.findViewById(R.id.buttonApply);
        buttonApply.setOnClickListener(v -> {
            if (debug) Log.d(TAG, "buttonApply OnClickListener()");
            // apply port data
            if (!ApplyPort(nActPort)) {
                OnAddPort(nActPort);
                return;
            }
            ShowPortConfig(nActPort);
        });

        spinnerType = view.findViewById(R.id.spinnerType);
        spinnerType.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if(position == (int)spinnerType.getTag())
                    return;

                if (debug) Log.d(TAG, "spinnerType OnItemSelectedListener(" + position + ") moduleInEdit=" + moduleInEdit);

                if (!moduleInEdit) return;     // restored selection, not a user edit

                if(nActPort == -1) return;

                // fetch module in queue to configure
                int portModuleIndex = getPortCfgModuleIndex(nActPort);
                if(portModuleIndex == -1) return;

                // module type combobox
                int type = position + 1;
                setPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_TYPE, type);
                setPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_BASE, type == 3 /*TYPE_HRD*/
                        ? 0xE0000
                        : 0x00000);
                OnAddPort(nActPort);
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {

            }
        });
        spinnerType.setTag(0);
        spinnerType.setSelection(0);

        spinnerSize = view.findViewById(R.id.spinnerSize);
        spinnerSize.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if(position == (int)spinnerSize.getTag())
                    return;

                if (debug) Log.d(TAG, "spinnerSize OnItemSelectedListener(" + position + ") moduleInEdit=" + moduleInEdit);

                if (!moduleInEdit) return;     // restored selection, not a user edit

                if(nActPort == -1) return;

                // fetch module in queue to configure
                int portModuleIndex = getPortCfgModuleIndex(nActPort);
                if(portModuleIndex == -1) return;

                // fetch combo box selection
                int size = getChipSizeFromSelectedPosition(position);

                // get new size
                setPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_SIZE, size);

                // reconfigure dialog settings
                OnAddPort(nActPort);
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {

            }
        });
        spinnerSize.setTag(7);
        spinnerSize.setSelection(7);

        spinnerChips = view.findViewById(R.id.spinnerChips);
        spinnerChips.setSelection(0);

        editTextFile = view.findViewById(R.id.editTextFile);

        buttonBrowse = view.findViewById(R.id.buttonBrowse);
        buttonBrowse.setOnClickListener(v -> OnBrowse());

        spinnerHardAddr = view.findViewById(R.id.spinnerHardAddr);
        spinnerHardAddr.setSelection(1);

        buttonTCPIP = view.findViewById(R.id.buttonTCPIP);
        buttonTCPIP.setOnClickListener(v -> {
            if (debug) Log.d(TAG, "buttonTCPIP OnClickListener()");

            if(nActPort == -1) return;

            int portModuleIndex = getPortCfgModuleIndex(nActPort); // module in queue to configure
            if(portModuleIndex == -1) return;

            // must be a HPIL module
            int type = getPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_TYPE);
            if(type == 4 /*TYPE_HPIL*/)
                // Propagate the edited endpoint to the mounted module data,
                // otherwise the change only lives in the editing copy and is
                // lost on OK for an already applied HP-IL module.
                OnEditTcpIpSettings(portModuleIndex, () -> modifyOriginalTCPData(nActPort, portModuleIndex));
        });

        return view;
    }

    private boolean saving = false;
    private boolean addingModule = false;       // a module was being added when Save was pressed
    private final android.os.Handler mainHandler = new android.os.Handler(android.os.Looper.getMainLooper());

    /**
     * Save, as the Emu71 manual changes modules (and emu-web's Apply does): a running
     * HP-71B is switched off ([f]OFF) first, the modules change while it sleeps, then
     * it is switched on again (ON) and configures them. A module pulled while the
     * HP-71B runs can leave it unable to configure the next one (Zenwand, then the
     * JPC ROM: ERR:Insufficient Memory).
     */
    void OnSave() {
        if (saving || !editorOpen) return;
        int state = calculatorOffState();
        if (nOldState != 0 /*SM_RUN*/ || state == PortPowerCycle.ASLEEP) {
            saveCurrPortConfig();
            dismiss();
            return;
        }
        saving = true;
        setCancelable(false);
        addingModule = moduleInEdit;
        moduleInEdit = false;
        ((Toolbar) requireView().findViewById(R.id.my_toolbar)).setSubtitle(R.string.port_save_switching_off);
        for (View control : new View[]{spinnerSelPort, listViewPortData, buttonAdd, buttonAbort,
                buttonDelete, buttonApply, spinnerType, spinnerSize, spinnerChips, editTextFile,
                buttonBrowse, spinnerHardAddr, buttonTCPIP}) control.setEnabled(false);

        // Remount once, with the original configuration, to let the firmware finish OFF.
        editPortConfigEnd(nOldState);
        power.start(state == PortPowerCycle.ON);
    }

    private final PortPowerCycle power = new PortPowerCycle() {
        @Override int offState() { return calculatorOffState(); }
        @Override void later(int ms, Runnable action) { mainHandler.postDelayed(action, ms); }
        @Override void key(int column, boolean down) { calculatorKey(column, down); }

        @Override boolean changeWhileAsleep() {
            int previous = editPortConfigStart();
            try {
                // A timer or key may have woken the CPU between polling and stopping it.
                if (calculatorOffState() != ASLEEP) return false;
                saveCurrPortConfig();
                return true;
            } finally {
                editPortConfigEnd(previous);
            }
        }

        @Override void finish(boolean changed) {
            if (changed) dismissAllowingStateLoss();
            else editAgain();
        }
    };

    /** The HP-71B did not switch off: nothing has changed in it, and the editor stays open with what was to be saved. */
    private void editAgain() {
        saving = false;
        setCancelable(true);
        nOldState = editPortConfigStart();
        ((Toolbar) requireView().findViewById(R.id.my_toolbar)).setSubtitle(null);
        spinnerSelPort.setEnabled(true);
        ShowPortConfig(nActPort);
        if (addingModule) OnAddPort(nActPort);
        new androidx.appcompat.app.AlertDialog.Builder(requireActivity())
                .setMessage(R.string.port_save_not_off).setPositiveButton(android.R.string.ok, null).show();
    }

    // The activity stops the native thread before super.onDestroy() dismisses dialogs.
    void closeEditor() {
        if (!editorOpen) return;
        editorOpen = false;
        mainHandler.removeCallbacksAndMessages(null);
        power.releaseKeys();
        cleanup();
        if (!saving) editPortConfigEnd(nOldState); // a power cycle already remounted the ports
    }

    @Override
    public void onDismiss(@NonNull DialogInterface dialog) {
        closeEditor();
        super.onDismiss(dialog);
    }

    @Override
    public void onCreateContextMenu(@NonNull ContextMenu menu, @NonNull View v, @Nullable ContextMenu.ContextMenuInfo menuInfo) {
        super.onCreateContextMenu(menu, v, menuInfo);

        if (debug) Log.d(TAG, "onCreateContextMenu()");

        if (v.getId() == R.id.listViewPortData) {
            Objects.requireNonNull(getActivity()).getMenuInflater().inflate(R.menu.fragment_port_settings_contextual_menu, menu);
            AdapterView.AdapterContextMenuInfo contextMenuInfo = (AdapterView.AdapterContextMenuInfo)menuInfo;
            if(contextMenuInfo != null) {
                int nModuleIndex = contextMenuInfo.position;
                int type = getPortCfgInteger(nActPort, nModuleIndex, PORT_DATA_TYPE);
                //MenuItem menuItemDelete = menu.findItem(R.id.contextual_menu_port_settings_delete);
                MenuItem menuItemDataLoad = menu.findItem(R.id.contextual_menu_port_settings_data_load);
                MenuItem menuItemDataSave = menu.findItem(R.id.contextual_menu_port_settings_data_save);
                MenuItem menuItemTcpipSettings = menu.findItem(R.id.contextual_menu_port_settings_tcpip_settings);
                if(type != 4 /*TYPE_HPIL*/) {
                    // RAM with data
                    // independent RAM signature?
                    boolean iramsig = getPortCfgInteger(nActPort, nModuleIndex, PORT_DATA_IRAMSIG) != 0;
                    if(menuItemDataLoad != null) menuItemDataLoad.setEnabled(iramsig);
                    if(menuItemDataSave != null) menuItemDataSave.setEnabled(iramsig);
                    if(menuItemTcpipSettings != null) menuItemTcpipSettings.setEnabled(false);
                } else {
                    if(menuItemDataLoad != null) menuItemDataLoad.setEnabled(false);
                    if(menuItemDataSave != null) menuItemDataSave.setEnabled(false);
                    if(menuItemTcpipSettings != null) menuItemTcpipSettings.setEnabled(true);
                }
            }
        }

        MenuItem.OnMenuItemClickListener listener = item -> {
            onContextItemSelected(item);
            return true;
        };

        for (int i = 0, n = menu.size(); i < n; i++)
            menu.getItem(i).setOnMenuItemClickListener(listener);
    }

    @Override
    public boolean onContextItemSelected(@NonNull MenuItem item) {
        if (debug) Log.d(TAG, "onContextItemSelected()");
        AdapterView.AdapterContextMenuInfo info = (AdapterView.AdapterContextMenuInfo) item.getMenuInfo();
        int portModuleIndex = info.position;
        int itemId = item.getItemId();
        if (itemId == R.id.contextual_menu_port_settings_delete) {
            configModuleDelete(nActPort, portModuleIndex);
            ShowPortConfig(nActPort);
            return true;
        } else if (itemId == R.id.contextual_menu_port_settings_data_load) {
            OnPortCfgDataLoad(portModuleIndex);
        } else if (itemId == R.id.contextual_menu_port_settings_data_save) {
            OnPortCfgDataSave(portModuleIndex);
        } else if (itemId == R.id.contextual_menu_port_settings_tcpip_settings) {
            OnEditTcpIpSettings(portModuleIndex, () -> {
                // Modify the original data to avoid a configuration changed on the whole module
                modifyOriginalTCPData(nActPort, portModuleIndex);

                ShowPortConfig(nActPort);

            });
        }
        return super.onContextItemSelected(item);
    }

    private void ShowPortConfig(int port) {
        if (debug) Log.d(TAG, "ShowPortConfig(" + port + ")");

        moduleInEdit = false;

        // clear configuration input fields
        configFilename = "";
        editTextFile.setText("");

        // enable configuration list box
        listViewPortData.setEnabled(true);

        // button control
        buttonAdd.setEnabled(true);
        //buttonDelete.setEnabled(true);
        buttonAbort.setEnabled(false);
        buttonApply.setEnabled(false);
        spinnerType.setEnabled(false);
        spinnerSize.setEnabled(false);
        spinnerChips.setEnabled(false);
        editTextFile.setEnabled(false);
        buttonBrowse.setEnabled(false);
        spinnerHardAddr.setEnabled(false);

        // fill the list box with the current data
        listItems.clear();
        adapterListViewPortData.notifyDataSetChanged();
        Utils.setListViewHeightBasedOnChildren(listViewPortData);

        int portIndex = 0;
        int exist = getPortCfgInteger(port, portIndex, PORT_DATA_EXIST);
        if(exist > 0) {

            do {
                String buffer = "";

                // module type
                String[] modType = getResources().getStringArray(R.array.port_configuration_mod_type);
                int type = getPortCfgInteger(port, portIndex, PORT_DATA_TYPE);
                buffer += type > 0 && type <= modType.length ? modType[type - 1] : "UNKNOWN";

                buffer += ", ";

                // hard wired address
                if (type == 3) { //TYPE_HRD
                    int base = getPortCfgInteger(port, portIndex, PORT_DATA_BASE);
                    buffer += String.format("%05X, ", base);
                }

                // size + no. of chips
                int nIndex = getPortCfgInteger(port, portIndex, PORT_DATA_SIZE) / 2048;
                int chips = getPortCfgInteger(port, portIndex, PORT_DATA_CHIPS);
                if (nIndex == 0)
                    buffer += String.format(Locale.US, "512B (%d)", chips);
                else
                    buffer += String.format(Locale.US, "%dK (%d)", nIndex, chips);

                // filename
                String fileName = getPortCfgString(port, portIndex, PORT_DATA_FILENAME);
                if (fileName != null && fileName.length() > 0) { // given filename
                    buffer += ", \"";
                    //buffer += fileName.substring(Math.max(0, fileNameLength - 36), fileNameLength);
                    String displayName = displayNameOf(fileName, fileName);
                    String moduleName = BundledModules.nameOfFile(BundledModuleRoms.bundledName(fileName));
                    if (moduleName != null)
                        displayName = moduleName;
                    int fileNameLength = displayName.length();
                    buffer += displayName.substring(Math.max(0, fileNameLength - 36), fileNameLength);
                    buffer += "\"";
                }

                // tcp/ip configuration
                if (type == 4) { //TYPE_HPIL
                    String lpszAddrOut = getPortCfgString(port, portIndex, PORT_DATA_ADDR_OUT);
                    int wPortOut = getPortCfgInteger(port, portIndex, PORT_DATA_PORT_OUT);
                    int wPortIn = getPortCfgInteger(port, portIndex, PORT_DATA_PORT_IN);
                    buffer += String.format(Locale.US, ", \"%s\", %d, %d", lpszAddrOut, wPortOut, wPortIn);
                    ++nUnits;                        // HPIL needs two entries (HPIL mailbox & ROM)
                }

                adapterListViewPortData.add(buffer);
                Utils.setListViewHeightBasedOnChildren(listViewPortData);

                exist = getPortCfgInteger(port, ++portIndex, PORT_DATA_EXIST);
            } while (exist > 0);
        }
    }

    private void OnAddPort(int nActPort) {

        if (debug) Log.d(TAG, "OnAddPort(" + nActPort + ")");

        moduleInEdit = true;

        // module in queue to configure
        int portModuleIndex = getPortCfgModuleIndex(nActPort);

        setPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_APPLY, 0); // module not applied


        // disable configuration list box
        listViewPortData.setEnabled(false);

        // button control
        buttonAdd.setEnabled(false);
        //buttonDelete.setEnabled(true);
        buttonAbort.setEnabled(true);
        buttonApply.setEnabled(true);

        // "Delete" button has now the meaning of "Abort"
        //SetDlgItemText(hDlg,IDC_CFG_DEL,_T("A&bort"));

        // module type combobox
        int type = getPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_TYPE);
        spinnerType.setTag(type - 1);
        spinnerType.setSelection(type - 1);
        spinnerType.setEnabled(true);

        // size combobox
        int sizeIndex = 0; // Datafile
        if (type == 1 /*TYPE_RAM*/) {
            int size = getPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_SIZE);
                 if(size == 1024) sizeIndex = 1; // 512 Byte
            else if(size ==     2048) sizeIndex = 2; // 1K Byte
            else if(size == 2 * 2048) sizeIndex = 3; // 2K Byte
            else if(size == 4 * 2048) sizeIndex = 4; // 4K Byte
            else if(size == 8 * 2048) sizeIndex = 5; // 8K Byte
            else if(size == 16 * 2048) sizeIndex = 6; // 16K Byte
            else if(size == 32 * 2048) sizeIndex = 7; // 32K Byte
            else if(size == 64 * 2048) sizeIndex = 8; // 64K Byte
            else if(size == 96 * 2048) sizeIndex = 9; // 96K Byte
            else if(size == 128 * 2048) sizeIndex = 10; // 128K Byte
            else if(size == 160 * 2048) sizeIndex = 11; // 160K Byte
            else if(size == 192 * 2048) sizeIndex = 12; // 192K Byte
            spinnerSize.setTag(sizeIndex);
            spinnerSize.setSelection(sizeIndex);
            spinnerSize.setEnabled(true);
        } else
            spinnerSize.setEnabled(false);

        // no. of chips combobox
        spinnerChips.setSelection(0); // select "Auto"
        spinnerChips.setEnabled(true);

        // enable filename when not RAM or RAM size = 0 selected
        boolean bFilename = type != 1 /*TYPE_RAM*/
                || sizeIndex == 0;
        if(!bFilename) // RAM with given size
            setPortCfgString(nActPort, portModuleIndex, PORT_DATA_FILENAME, ""); // no filename
        configFilename = getPortCfgString(nActPort, portModuleIndex, PORT_DATA_FILENAME);
        editTextFile.setText(displayNameOf(configFilename, ""));
        editTextFile.setEnabled(bFilename);
        buttonBrowse.setEnabled(bFilename);

        // hpil interface or hard wired address
        if (type == 4 /*TYPE_HPIL*/) { // HPIL interface

            spinnerHardAddr.setEnabled(false);

            String addrOut = getPortCfgString(nActPort, portModuleIndex, PORT_DATA_ADDR_OUT);
            if (addrOut == null) { // first call
                // init tpc/ip settings with default values
                setDefaultEndpoint(portModuleIndex);
            }

            // activate configuration button
            buttonTCPIP.setEnabled(true);
        } else { // default

            // deactivate configuration button
            buttonTCPIP.setEnabled(false);

            if (type == 3 /*TYPE_HRD*/) { // hard wired chip
                int baseAddress = getPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_BASE);
                spinnerHardAddr.setSelection(baseAddress == 0 ? 0 : 1);
                spinnerHardAddr.setEnabled(true);
            }
            else
                spinnerHardAddr.setEnabled(false);
        }
    }

    private void setDefaultEndpoint(int index) {
        setPortCfgString(nActPort, index, PORT_DATA_ADDR_OUT, "localhost");
        setPortCfgInteger(nActPort, index, PORT_DATA_PORT_OUT, 60001);
        setPortCfgInteger(nActPort, index, PORT_DATA_PORT_IN, 60000);
    }

    private boolean ApplyPort(int nPort) {
        if (debug) Log.d(TAG, "ApplyPort(" + nPort + ")");

        int portDataType = spinnerType.getSelectedItemPosition() + 1;
        String portDataFilename = configFilename;
        int portDataSize = getChipSizeFromSelectedPosition(spinnerSize.getSelectedItemPosition());
        int portDataHardAddr = (spinnerHardAddr.getSelectedItemPosition() == 0 ? 0x00000 : 0xE0000);
        int portDataChips = spinnerChips.getSelectedItemPosition();

        if(applyPort(nPort, portDataType, portDataFilename, portDataSize, portDataHardAddr, portDataChips)) {
            if (debug) Log.d(TAG, "ApplyPort(" + nPort + ") applyPort succeed");
            buttonAdd.requestFocus();
            return true;
        }
        return false;
    }

    private int getChipSizeFromSelectedPosition(int position) {
        switch (position) {
            case 0: return 0; // Datafile
            case 1: return 1024; // 512 Byte
            case 2: return     2048; // 1K Byte
            case 3: return 2 * 2048; // 2K Byte
            case 4: return 4 * 2048; // 4K Byte
            case 5: return 8 * 2048; // 8K Byte
            case 6: return 16 * 2048; // 16K Byte
            case 7: return 32 * 2048; // 32K Byte
            case 8: return 64 * 2048; // 64K Byte
            case 9: return 96 * 2048; // 96K Byte
            case 10: return 128 * 2048; // 128K Byte
            case 11: return 160 * 2048; // 160K Byte
            case 12: return 192 * 2048; // 192K Byte
        }
        return 0;
    }

    private String displayNameOf(String filename, String fallback) {
        String bundled = BundledModuleRoms.bundledName(filename);
        if (bundled != null)
            return bundled;
        try {
            String name = Utils.getFileName(getContext(), filename);
            return name != null ? name : fallback;
        } catch(Exception e) {
            return fallback;
        }
    }

    // The bundled module ROMs (doc/bundled-roms.md) are offered first; the
    // last entry opens the Android document picker as before.
    private void OnBrowse() {
        List<String> modules;
        try {
            modules = BundledModuleRoms.moduleNames(requireContext().getAssets().list(BundledModuleRoms.ASSET_FOLDER));
        } catch (IOException e) {
            modules = new ArrayList<>();
        }
        if (modules.isEmpty()) {
            OnBrowseDocument();
            return;
        }
        final List<String> choices = modules;
        String[] items = new String[choices.size() + 1];
        for (int i = 0; i < choices.size(); i++) {
            String moduleName = BundledModules.nameOfFile(choices.get(i));
            items[i] = moduleName != null
                    ? getString(R.string.port_rom_bundled_module_item, moduleName, choices.get(i))
                    : getString(R.string.port_rom_bundled_item, choices.get(i));
        }
        items[choices.size()] = getString(R.string.port_rom_browse_device);
        new AlertDialog.Builder(requireContext())
                .setTitle(R.string.port_rom_choose_title)
                .setItems(items, (dialog, which) -> {
                    if (which == choices.size()) {
                        OnBrowseDocument();
                    } else {
                        configFilename = BundledModuleRoms.pathFor(choices.get(which));
                        editTextFile.setText(choices.get(which));
                    }
                })
                .show();
    }

    // Included modules: the bundled module images by name (BundledModules).
    // A choice adds every part of the module to the port, applied as Add,
    // type, file, chips and Apply would; Save keeps it, as for any module.
    private void OnIncludedModules() {
        List<String> assets;
        try {
            String[] names = requireContext().getAssets().list(BundledModuleRoms.ASSET_FOLDER);
            assets = names != null ? Arrays.asList(names) : new ArrayList<>();
        } catch (IOException e) {
            assets = new ArrayList<>();
        }
        final List<BundledModules.Module> modules = BundledModules.available(assets);
        if (modules.isEmpty())
            return;
        String[] items = new String[modules.size()];
        for (int i = 0; i < modules.size(); i++) {
            items[i] = getString(R.string.port_included_module_item, modules.get(i).name, modules.get(i).source);
            int only = BundledModules.onlyPort(modules.get(i));
            if (only >= 0)
                items[i] += getString(R.string.port_included_module_only_port, only);
        }
        new AlertDialog.Builder(requireContext())
                .setTitle(getString(R.string.port_included_modules_title, nActPort))
                .setItems(items, (dialog, which) -> addIncludedModule(modules.get(which)))
                .show();
    }

    private void addIncludedModule(BundledModules.Module module) {
        int only = BundledModules.onlyPort(module);
        if (only >= 0 && only != nActPort) {           // the Diagnostic ROM replaces the system ROM in Port 1
            new AlertDialog.Builder(requireContext())
                    .setMessage(getString(R.string.port_included_module_wrong_port, module.name, only))
                    .setPositiveButton(R.string.message_ok, null)
                    .show();
            return;
        }
        deleteNotAppliedModule(nActPort);              // a module being added by hand is dropped
        boolean installed = module.install(new BundledModules.Port() {
            @Override public boolean append(BundledModules.Part part) {
                addNewPort(nActPort, -1);
                if (part.type == BundledModules.TYPE_HPIL)
                    setDefaultEndpoint(getPortCfgModuleIndex(nActPort));
                if (applyPort(nActPort, part.type, BundledModuleRoms.pathFor(part.file), 0, part.base, part.chips))
                    return true;
                configModuleAbort(nActPort);
                return false;
            }

            @Override public void removeLast() {
                configModuleDelete(nActPort, getPortCfgModuleIndex(nActPort));
            }
        });
        if (!installed) Utils.showAlert(requireContext(), getString(R.string.message_file_not_read));
        ShowPortConfig(nActPort);
    }

    private void OnBrowseDocument() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f71_filename) + "rom.bin");
        startActivityForResult(intent, INTENT_OPEN_ROM);
    }

    int portModuleIndexForDataSaveLoad = -1;
    private void OnPortCfgDataLoad(int portModuleIndex) {
        portModuleIndexForDataSaveLoad = portModuleIndex;

        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f71_filename) + "-ram.bin");
        startActivityForResult(intent, INTENT_DATA_LOAD);
    }
    private final org.emulator.calculator.PendingExport ramExport = new org.emulator.calculator.PendingExport();

    @Override public void onSaveInstanceState(@NonNull Bundle state) {
        super.onSaveInstanceState(state);
        ramExport.save(state);
    }

    private void OnPortCfgDataSave(int portModuleIndex) {
        if (!ramExport.prepare(requireContext(), path -> dataSave(nActPort, portModuleIndex, path))) {
            Utils.showAlert(requireContext(), getString(R.string.port_data_save_failed));
            return;
        }

        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_TITLE, getString(R.string.f71_filename) + "-ram.bin");
        // INTENT_DATA_SAVE, not INTENT_OPEN_ROM: the ROM handler would just
        // overwrite the module file name and never call dataSave().
        startActivityForResult(intent, INTENT_DATA_SAVE);
    }

    private void OnEditTcpIpSettings(int portModuleIndex, Runnable endCallback) {
        View view = requireActivity().getLayoutInflater().inflate(R.layout.fragment_port_settings_edit_tcp, null);
        EditText editTextAddrOut = view.findViewById(R.id.editTextAddrOut);
        String addressOut = getPortCfgString(nActPort, portModuleIndex, PORT_DATA_ADDR_OUT);
        editTextAddrOut.setText(addressOut);
        EditText editTextPortOut = view.findViewById(R.id.editTextPortOut);
        int portOut = getPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_PORT_OUT);
        editTextPortOut.setText("" + portOut);
        EditText editTextPortIn = view.findViewById(R.id.editTextPortIn);
        int portIn = getPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_PORT_IN);
        editTextPortIn.setText("" + portIn);
        AlertDialog dialog = new AlertDialog.Builder(Objects.requireNonNull(getContext()))
                .setTitle(R.string.fragment_port_settings_edit_tcp_title)
                .setView(view)
                .setPositiveButton(R.string.message_ok, null)
                .setNegativeButton(R.string.message_cancel, (ignored, whichButton) -> {})
                .create();
        // Install after show: an invalid form must remain open, and no native
        // configuration (including the host) changes until BOTH ports validate.
        dialog.setOnShowListener(ignored -> dialog.getButton(DialogInterface.BUTTON_POSITIVE)
                .setOnClickListener(button -> {
                    int portOutValue = HpilPortNumber.parse(editTextPortOut.getText().toString());
                    int portInValue = HpilPortNumber.parse(editTextPortIn.getText().toString());
                    String error = "Enter a decimal port from 1 to 65535";
                    editTextPortOut.setError(portOutValue < 0 ? error : null);
                    editTextPortIn.setError(portInValue < 0 ? error : null);
                    if (portOutValue < 0 || portInValue < 0) {
                        (portOutValue < 0 ? editTextPortOut : editTextPortIn).requestFocus();
                        return;
                    }
                    setPortCfgString(nActPort, portModuleIndex, PORT_DATA_ADDR_OUT,
                            editTextAddrOut.getText().toString());
                    setPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_PORT_OUT, portOutValue);
                    setPortCfgInteger(nActPort, portModuleIndex, PORT_DATA_PORT_IN, portInValue);
                    if (endCallback != null) endCallback.run();
                    dialog.dismiss();
                }));
        dialog.show();
    }

    @Override
    public void onActivityResult(int requestCode, int resultCode, @Nullable Intent data) {
        if (requestCode == INTENT_DATA_SAVE && !ramExport.finish(requireContext(), resultCode, data))
            Utils.showAlert(requireContext(), getString(R.string.port_data_save_failed));
        if(resultCode == Activity.RESULT_OK && data != null) {
            if (requestCode == INTENT_OPEN_ROM) {
                Uri uri = data.getData();
                configFilename = uri.toString();
                String displayName = "";
                try {
                    displayName = Utils.getFileName(getContext(), configFilename);
                } catch(Exception e) {
                    // Do nothing
                }
                editTextFile.setText(displayName);
                Utils.makeUriPersistableReadOnly(getContext(), data, uri);
            } else if(requestCode == INTENT_DATA_LOAD && portModuleIndexForDataSaveLoad >= 0) {
                Uri uri = data.getData();
                if (uri == null || !dataLoad(nActPort, portModuleIndexForDataSaveLoad, uri.toString()))
                    Utils.showAlert(requireContext(), getString(R.string.message_file_not_read));
                portModuleIndexForDataSaveLoad = -1;
            }
        }
        super.onActivityResult(requestCode, resultCode, data);
    }
}
